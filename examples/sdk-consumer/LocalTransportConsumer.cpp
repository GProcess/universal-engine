#include <ue/boundary/FramedEndpoint.hpp>
#include <ue/process/ExternalProcess.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <latch>
#include <source_location>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <vector>

#if defined(UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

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

    [[maybe_unused]] void PairTests()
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
        Check(!LocalEndpoint::Adopt(ue::boundary::detail::InvalidEndpoint));

        auto live = Take(LocalEndpoint::CreatePair());
        std::latch ready{1};
        std::stop_source cancellation;
        auto waiting = [&]
        {
            std::array<std::byte, 1> buffer{};
            ready.count_down();
            const auto result = live[0].Read(buffer, cancellation.get_token(), Deadline());
            Check(result.Stop == ETransferStop::Cancelled);
        };
        std::jthread reader{waiting};
        ready.wait();
        cancellation.request_stop();
        reader.join();

        // The adopted endpoint is a distinct, explicitly duplicated owner.
#if defined(_WIN32)
        HANDLE native = nullptr;
        Check(::DuplicateHandle(::GetCurrentProcess(), live[1].Native(), ::GetCurrentProcess(),
                                &native, 0, TRUE, DUPLICATE_SAME_ACCESS));
        auto adopted = Take(LocalEndpoint::Adopt(native));
        DWORD flags = 0;
        Check(::GetHandleInformation(adopted.Native(), &flags));
        Check((flags & HANDLE_FLAG_INHERIT) == 0);
#else
        const int native = ::fcntl(live[1].Native(), F_DUPFD, 4);
        Check(native >= 4);
        auto adopted = Take(LocalEndpoint::Adopt(native));
        Check((::fcntl(adopted.Native(), F_GETFD) & FD_CLOEXEC) != 0);
#endif
        live[1].Close();
        Check(adopted.Write(std::array{std::byte{9}}, {}, Deadline()).Transferred == 1);
        Check(live[0].Read(byte, {}, Deadline()).Transferred == 1 && byte[0] == std::byte{9});
    }

    [[maybe_unused]] void FrameTests()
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

    [[maybe_unused]] void DuplexAndBackpressure()
    {
        auto pair = Take(LocalEndpoint::CreatePair());
        FramedEndpoint left{std::move(pair[0])};
        FramedEndpoint right{std::move(pair[1])};
        std::vector<std::byte> payload(512 * 1024, std::byte{0x5a});
        const SFrameView frame{"test.payload", BytesRepresentation, {1, 0, 0}, {1, 0, 0}, payload};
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
#if defined(__linux__)
        const int capacity = 4096;
        Check(::setsockopt(blocked[0].Native(), SOL_SOCKET, SO_SNDBUF, &capacity,
                           sizeof(capacity)) == 0);
#endif
        FramedEndpoint sender{std::move(blocked[0]), MaximumBodyLimit};
        payload.resize(8 * 1024 * 1024, std::byte{0x5a});
        const SFrameView large{"test.payload", BytesRepresentation, {1, 0, 0}, {1, 0, 0}, payload};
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

    using NativeToken = decltype(LocalEndpoint{}.Native());

    bool ExactEndpoint(const SProcessSpecification&, const LocalEndpoint& endpoint,
                       void* context) noexcept
    {
        return context && endpoint.Native() == *static_cast<const NativeToken*>(context);
    }

    SProcessSpecification Spec(const std::filesystem::path& fixture,
                               std::vector<std::string> arguments = {"--ipc-echo"})
    {
        SProcessSpecification spec{
            fixture, std::filesystem::current_path(), std::move(arguments), {}};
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

    [[maybe_unused]] void ChildTest(const std::filesystem::path& fixture)
    {
        constexpr SProcessPolicy policy{&Allow, &Allow, &Allow, nullptr};
        auto denied = policy;
        denied.Authorize = &DenyTransfer;
        auto refusedPair = Take(LocalEndpoint::CreatePair());
        auto expected = refusedPair[1].Native();
        const auto refused = ExternalProcess::LaunchWithEndpoint(
            Take(PreparedProcess::Prepare(Spec(fixture), policy)), denied,
            std::move(refusedPair[1]), {&ExactEndpoint, &expected});
        Check(!refused && refused.error().Phase == EProcessLaunchPhase::Admission &&
              !refused.error().NativeCodeMayHaveRun && !refusedPair[1].HasValue());
        auto wrong = Take(LocalEndpoint::CreatePair());
        expected = wrong[0].Native();
        const auto wrongEndpoint = ExternalProcess::LaunchWithEndpoint(
            Take(PreparedProcess::Prepare(Spec(fixture), policy)), policy, std::move(wrong[1]),
            {&ExactEndpoint, &expected});
        Check(!wrongEndpoint && !wrongEndpoint.error().NativeCodeMayHaveRun);
#if defined(_WIN32)
        SECURITY_ATTRIBUTES attributes{static_cast<DWORD>(sizeof(SECURITY_ATTRIBUTES)), nullptr,
                                       TRUE};
        const ue::boundary::detail::EndpointOwner sentinel{
            ::CreateEventW(&attributes, TRUE, FALSE, nullptr)};
        Check(ue::boundary::detail::ValidEndpoint(sentinel.Value));
        const auto sentinelToken = std::to_string(reinterpret_cast<std::uintptr_t>(sentinel.Value));
#else
        const ue::boundary::detail::EndpointOwner source{::open("/dev/null", O_RDONLY | O_CLOEXEC)};
        Check(source.Value >= 0);
        const ue::boundary::detail::EndpointOwner sentinel{::fcntl(source.Value, F_DUPFD, 64)};
        Check(sentinel.Value >= 64);
        const auto sentinelToken = std::to_string(sentinel.Value);
#endif
        auto pair = Take(LocalEndpoint::CreatePair());
        expected = pair[1].Native();
        auto spec = Spec(fixture, {"--ipc-echo", sentinelToken});
        auto child = Take(ExternalProcess::LaunchWithEndpoint(
            Take(PreparedProcess::Prepare(std::move(spec), policy)), policy, std::move(pair[1]),
            {&ExactEndpoint, &expected}));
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
#if defined(_WIN32)
        Check(::WaitForSingleObject(sentinel.Value, 0) == WAIT_TIMEOUT);
#endif
    }

#if defined(UE_LOCAL_TRANSPORT_BENCHMARK) || defined(UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK)
    constexpr SProcessPolicy BenchmarkPolicy{&Allow, &Allow, &Allow, nullptr};

    template <typename Child> void Exchange(Child& child, LocalEndpoint parent)
    {
        FramedEndpoint channel{std::move(parent)};
        const auto golden = Golden();
        Check(channel.Send(golden, {}, Deadline()).Transferred == golden.size());
        std::vector<std::byte> received;
        Check(channel.Receive(received, {}, Deadline()).Stop == ETransferStop::Completed);
        Check(std::equal(received.begin(), received.end(), golden.begin(), golden.end()));
        const auto exit = Take(child.Wait(Deadline()));
        Check(exit && *exit == SProcessExit{EProcessExitKind::NativeExitCode, 42});
        Check(child.Release());
    }

    void Reference(std::unique_ptr<SProcessSpecification> spec, LocalEndpoint childEndpoint,
                   LocalEndpoint parent)
    {
        // Same native handoff and checks, without the prepared/owner facade.
        spec->Arguments.emplace_back(20, '9');
        const auto valid = ue::process::detail::Validate(*spec);
        spec->Arguments.pop_back();
        Check(valid);
        Check(
            ue::process::detail::Admitted(*spec, BenchmarkPolicy, EProcessAdmissionPhase::Launch));
        Check(BenchmarkPolicy.Authorize(*spec, EProcessAdmissionPhase::Abandonment, nullptr));
        Check(BenchmarkPolicy.Authorize(*spec, EProcessAdmissionPhase::EndpointTransfer, nullptr));
        auto expected = childEndpoint.Native();
        Check(ExactEndpoint(*spec, childEndpoint, &expected));
        auto child = Take(ue::process::detail::NativeChild::Start(*spec, &childEndpoint));
        childEndpoint.Close();
        Exchange(child, std::move(parent));
    }

    void Engine(PreparedProcess prepared, LocalEndpoint childEndpoint, LocalEndpoint parent)
    {
        auto expected = childEndpoint.Native();
        auto child = Take(ExternalProcess::LaunchWithEndpoint(std::move(prepared), BenchmarkPolicy,
                                                              std::move(childEndpoint),
                                                              {&ExactEndpoint, &expected}));
        Exchange(child, std::move(parent));
    }

    struct SMeasurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
    };

    template <typename Operation>
    void Measure(Operation operation, SMeasurements& result, std::size_t sample)
    {
#if defined(UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            operation();
        }
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Releases += stats.Deallocations;
#else
        const auto start = MonotonicClock::now();
        operation();
        const auto end = MonotonicClock::now();
        result.Time[sample] = std::chrono::duration<double, std::micro>(end - start).count();
#endif
    }

    void Report(std::string_view name, SMeasurements& result)
    {
#if defined(UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 operations, C++ allocations " << result.Allocations
                  << ", requested bytes " << result.Bytes << ", releases " << result.Releases
                  << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " min/median/max (us): " << result.Time.front() << '/'
                  << result.Time[3] << '/' << result.Time.back() << '\n';
#endif
    }

    void Benchmark(const std::filesystem::path& fixture, const std::filesystem::path& marker)
    {
        SMeasurements ref{}, engine{};
        for (std::size_t i = 0; i < ref.Time.size(); ++i)
        {
            auto spec = Spec(fixture);
            auto raw = std::make_unique<SProcessSpecification>(spec);
            auto prepared = Take(PreparedProcess::Prepare(std::move(spec), BenchmarkPolicy));
            auto a = Take(LocalEndpoint::CreatePair());
            auto b = Take(LocalEndpoint::CreatePair());
            auto reference = [&] { Reference(std::move(raw), std::move(a[1]), std::move(a[0])); };
            auto ue = [&] { Engine(std::move(prepared), std::move(b[1]), std::move(b[0])); };
            if (i % 2 == 0)
            {
                Measure(reference, ref, i);
                Measure(ue, engine, i);
            }
            else
            {
                Measure(ue, engine, i);
                Measure(reference, ref, i);
            }
        }
        Report("Reference child handoff and frame exchange", ref);
        Report("Universal Engine child handoff and frame exchange", engine);
#if defined(UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK)
        using ue::benchmarks::AllocationScope;
        using ue::benchmarks::SAllocationStats;
        SAllocationStats control{};
        {
            const AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);
        const auto path = marker.u8string();
        const std::string text{reinterpret_cast<const char*>(path.data()), path.size()};
        const auto touch = Spec(fixture, {"--ipc-touch", text});
        std::filesystem::remove(marker);
        SAllocationStats baseline{};
        {
            auto pair = Take(LocalEndpoint::CreatePair());
            auto prepared = Take(PreparedProcess::Prepare(touch, BenchmarkPolicy));
            auto expected = pair[1].Native();
            const AllocationScope tracking{baseline};
            auto child = Take(ExternalProcess::LaunchWithEndpoint(
                std::move(prepared), BenchmarkPolicy, std::move(pair[1]),
                {&ExactEndpoint, &expected}));
            const auto exit = Take(child.Wait(Deadline()));
            Check(exit && *exit == SProcessExit{EProcessExitKind::NativeExitCode, 42});
            Check(child.Release());
        }
        Check(baseline.Attempts > 0 && std::filesystem::exists(marker));
        for (std::uint64_t i = 1; i <= baseline.Attempts; ++i)
        {
            std::filesystem::remove(marker);
            auto pair = Take(LocalEndpoint::CreatePair());
            auto prepared = Take(PreparedProcess::Prepare(touch, BenchmarkPolicy));
            auto expected = pair[1].Native();
            SAllocationStats stats{};
            stats.FailOnAttempt = i;
            {
                const AllocationScope tracking{stats};
                const auto failure = ExternalProcess::LaunchWithEndpoint(
                    std::move(prepared), BenchmarkPolicy, std::move(pair[1]),
                    {&ExactEndpoint, &expected});
                Check(!failure && !failure.error().NativeCodeMayHaveRun);
                Check(failure.error().Error == std::errc::not_enough_memory);
            }
            Check(stats.Attempts == i && !std::filesystem::exists(marker));
        }
        std::cout << "Injected child endpoint launch failures: " << baseline.Attempts << '/'
                  << baseline.Attempts << '\n';
#else
        (void)marker;
#endif
    }
#endif
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc == 3);
    const auto fixture = std::filesystem::absolute(std::filesystem::path{argv[1]});
#if defined(UE_LOCAL_TRANSPORT_BENCHMARK) || defined(UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK)
    const auto marker = std::filesystem::absolute(std::filesystem::path{argv[2]});
    Benchmark(fixture, marker);
#else
    PairTests();
    FrameTests();
    DuplexAndBackpressure();
    ChildTest(fixture);
    std::cout << "Local transport and independent child: OK\n";
#endif
}
