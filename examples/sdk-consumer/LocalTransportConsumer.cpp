#include <ue/boundary/FramedEndpoint.hpp>
#include <ue/process/ExternalProcess.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <source_location>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <vector>

namespace
{
    using namespace ue::boundary;
    using namespace ue::process;
    using ue::execution::ETransferStop;
    using ue::execution::MonotonicClock;

    static_assert(!std::is_copy_constructible_v<LocalEndpoint>);
    static_assert(std::is_nothrow_move_constructible_v<LocalEndpoint>);

    template <typename T>
    void Check(const T& value, std::source_location where = std::source_location::current())
    {
        if (!value)
        {
            std::cerr << "Local transport assertion failed at line " << where.line() << '\n';
            if constexpr (requires { value.error().message(); })
                std::cerr << value.error().message() << '\n';
            else if constexpr (requires { value.error().Error.message(); })
                std::cerr << value.error().Error.message() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
    }

    auto Deadline()
    {
        return MonotonicClock::now() + std::chrono::seconds{15};
    }

    auto Golden()
    {
        const std::array payload{std::byte{5}};
        std::array<std::byte, 47> result{};
        Check(EncodeFrame({"x.y", "z.w", {1, 2, 3}, {4, 5, 6}, payload}, result) == result.size());
        return result;
    }

    void PairTests()
    {
        auto pair = Take(LocalEndpoint::CreatePair());
        auto moved = std::move(pair[0]);
        Check(moved.HasValue() && !pair[0].HasValue());
        std::array<std::byte, 1> byte{};
        Check(moved.Read(byte, {}, MonotonicClock::now()).Stop == ETransferStop::Expired);
        std::stop_source stop;
        stop.request_stop();
        Check(moved.Read(byte, stop.get_token(), Deadline()).Stop == ETransferStop::Cancelled);
        Check(pair[1].Write(std::array{std::byte{7}}, {}, Deadline()).Transferred == 1);
        Check(moved.Read(byte, stop.get_token(), Deadline()).Transferred == 1);
        Check(byte.front() == std::byte{7});
        pair[1].Close();
        Check(moved.Read(byte, {}, Deadline()).Stop == ETransferStop::EndOfStream);
        moved.Close();
        Check(moved.Read(byte).Stop == ETransferStop::Failed);
    }

    void FrameTests()
    {
        auto pair = Take(LocalEndpoint::CreatePair());
        FramedEndpoint left{std::move(pair[0])};
        FramedEndpoint right{std::move(pair[1])};
        const auto golden = Golden();
        std::vector<std::byte> received;
        auto echo = [&]
        {
            std::vector<std::byte> input;
            Check(right.Receive(input, {}, Deadline()).Stop == ETransferStop::Completed);
            Check(std::equal(input.begin(), input.end(), golden.begin(), golden.end()));
            Check(right.Send(input, {}, Deadline()).Transferred == input.size());
        };
        std::jthread peer{echo};
        Check(left.Send(golden, {}, Deadline()).Transferred == golden.size());
        Check(left.Receive(received, {}, Deadline()).Stop == ETransferStop::Completed);
        Check(std::equal(received.begin(), received.end(), golden.begin(), golden.end()));
        peer.join();
        right.Close();
        Check(left.Receive(received, {}, Deadline()).Stop == ETransferStop::EndOfStream);

        auto broken = Take(LocalEndpoint::CreatePair());
        FramedEndpoint receiver{std::move(broken[0])};
        Check(broken[1].Write(std::span{golden}.first(5), {}, Deadline()).Transferred == 5);
        broken[1].Close();
        const auto result = receiver.Receive(received, {}, Deadline());
        Check(result.Stop == ETransferStop::Failed && result.Transferred == 5 &&
              result.Error == std::errc::protocol_error && received.empty());
        Check(!receiver.HasValue());
        Check(receiver.Receive(received, {}, Deadline()).Stop == ETransferStop::Failed);

        auto corrupt = Take(LocalEndpoint::CreatePair());
        FramedEndpoint checked{std::move(corrupt[0])};
        auto invalid = golden;
        invalid[0] = std::byte{0};
        Check(corrupt[1].Write(invalid, {}, Deadline()).Transferred == invalid.size());
        const auto refused = checked.Receive(received, {}, Deadline());
        Check(refused.Stop == ETransferStop::Failed && refused.Transferred == FrameHeaderSize);
        Check(!checked.HasValue() && received.empty());
    }

    void DuplexAndBackpressure()
    {
        auto pair = Take(LocalEndpoint::CreatePair());
        FramedEndpoint left{std::move(pair[0])};
        FramedEndpoint right{std::move(pair[1])};
        std::vector<std::byte> payload(512 * 1024, std::byte{0x5a});
        const SFrameView frame{"test.payload", BytesRepresentation, {1, 0, 0}, {1, 0, 0},
                               payload};
        std::vector<std::byte> encoded(Take(EncodedSize(frame)));
        Check(EncodeFrame(frame, encoded));
        auto send = [&](FramedEndpoint& endpoint)
        {
            const auto sent = endpoint.Send(encoded, {}, Deadline());
            Check(sent.Stop == ETransferStop::Completed && sent.ProgressKnown);
            Check(sent.Transferred == encoded.size());
        };
        auto receive = [&](FramedEndpoint& endpoint)
        {
            std::vector<std::byte> data;
            const auto got = endpoint.Receive(data, {}, Deadline());
            Check(got.Stop == ETransferStop::Completed && got.ProgressKnown);
            Check(got.Transferred == encoded.size() && data == encoded);
        };
        // Each endpoint has a concurrent reader and writer. The payload
        // exceeds the requested Windows pipe buffer; no sleeps as oracles.
        std::jthread a{send, std::ref(left)};
        std::jthread b{send, std::ref(right)};
        std::jthread c{receive, std::ref(left)};
        std::jthread d{receive, std::ref(right)};
        a.join();
        b.join();
        c.join();
        d.join();

        auto blocked = Take(LocalEndpoint::CreatePair());
        FramedEndpoint sender{std::move(blocked[0]), MaximumBodyLimit};
        payload.resize(8 * 1024 * 1024, std::byte{0x5a});
        const SFrameView large{"test.payload", BytesRepresentation, {1, 0, 0}, {1, 0, 0},
                               payload};
        encoded.resize(Take(EncodedSize(large, MaximumBodyLimit)));
        Check(EncodeFrame(large, encoded, MaximumBodyLimit));
        // No reader exists. The native finite buffer cannot accept the
        // complete 8 MiB frame on the initial supported profiles.
        const auto partial = sender.Send(encoded, {}, MonotonicClock::now());
        Check(partial.Stop == ETransferStop::Expired);
        Check(partial.Transferred < encoded.size());
        Check(partial.Transferred || !partial.ProgressKnown);
        Check(!sender.HasValue());
    }

    bool Allow(const SProcessSpecification&, EProcessAdmissionPhase, void*) noexcept
    {
        return true;
    }

    bool DenyTransfer(const SProcessSpecification&, EProcessAdmissionPhase phase, void*) noexcept
    {
        return phase != EProcessAdmissionPhase::EndpointTransfer;
    }

    SProcessSpecification Spec(const std::filesystem::path& fixture)
    {
        SProcessSpecification spec{fixture, std::filesystem::current_path(), {"--ipc-echo"}, {}};
#if defined(_WIN32)
        for (const auto* name : {L"SystemRoot", L"PATH", L"ASAN_OPTIONS"})
        {
            const DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
            if (!size)
                continue;
            std::wstring value(size, L'\0');
            const DWORD length = ::GetEnvironmentVariableW(name, value.data(), size);
            Check(length > 0 && length < size);
            value.resize(length);
            const int count =
                ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                      static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
            Check(count > 0);
            std::string utf8(static_cast<std::size_t>(count), '\0');
            Check(::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), utf8.data(), count, nullptr,
                                        nullptr) == count);
            std::string ascii;
            for (const wchar_t c : std::wstring_view{name})
                ascii += static_cast<char>(c);
            spec.Environment.push_back({std::move(ascii), std::move(utf8)});
        }
#else
        for (const auto* name : {"ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS"})
            if (const char* value = std::getenv(name))
                spec.Environment.push_back({name, value});
#endif
        return spec;
    }

    void ChildTest(const std::filesystem::path& fixture)
    {
        constexpr SProcessPolicy policy{&Allow, &Allow, &Allow, nullptr};
        auto denied = policy;
        denied.Authorize = &DenyTransfer;
        auto refusedPair = Take(LocalEndpoint::CreatePair());
        const auto refused = ExternalProcess::LaunchWithEndpoint(
            Take(PreparedProcess::Prepare(Spec(fixture), policy)), denied,
            std::move(refusedPair[1]));
        Check(!refused && refused.error().Phase == EProcessLaunchPhase::Admission &&
              !refused.error().NativeCodeMayHaveRun && !refusedPair[1].HasValue());
        auto pair = Take(LocalEndpoint::CreatePair());
        auto child = Take(ExternalProcess::LaunchWithEndpoint(
            Take(PreparedProcess::Prepare(Spec(fixture), policy)), policy, std::move(pair[1])));
        Check(!pair[1].HasValue());
        FramedEndpoint channel{std::move(pair[0])};
        const auto golden = Golden();
        Check(channel.Send(golden, {}, Deadline()).Transferred == golden.size());
        std::vector<std::byte> received;
        Check(channel.Receive(received, {}, Deadline()).Stop == ETransferStop::Completed);
        Check(std::equal(received.begin(), received.end(), golden.begin(), golden.end()));
        const auto exit = Take(child.Wait(Deadline()));
        Check(exit && *exit == SProcessExit{EProcessExitKind::NativeExitCode, 42});
        Check(child.Release());
        Check(channel.Receive(received, {}, Deadline()).Stop == ETransferStop::EndOfStream);
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc == 2);
    PairTests();
    FrameTests();
    DuplexAndBackpressure();
    ChildTest(std::filesystem::absolute(std::filesystem::path{argv[1]}));
    std::cout << "Local transport and independent child: OK\n";
}
