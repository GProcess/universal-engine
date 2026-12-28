#if defined(UE_ALLOCATION_FAILURE_INJECTION)
#include "AllocationTracking.hpp"
#endif
#include "interop/ExternalExchange.hpp"
#include "interop/NativeExchange.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <source_location>

namespace
{
    namespace io = ue::interop;
    namespace process = ue::process;
    namespace wire = ue::process::interaction;
    using Outcome = process::EExternalOutcome;
    using Bytes = std::vector<std::byte>;
    constexpr ue::SVersion Version{1, 0, 0};
    constexpr std::byte Sentinel{0x5a};

    constexpr io::SExchange Echo(std::string_view name, io::ERepresentation representation)
    {
        const io::SExpectedValue value{name, Version, representation, Version};
        return {{name, Version, "sample.echo", name, Version}, value, value};
    }

    constexpr std::array Routes{Echo("sample.bytes", io::ERepresentation::Bytes),
                                Echo("sample.text", io::ERepresentation::Utf8),
                                Echo("sample.records", io::ERepresentation::KeyedUInt64)};

    template <class T>
    void Check(const T& result, std::source_location where = std::source_location::current())
    {
        if (!result)
        {
            std::cerr << "Exchange check failed at " << where.line() << '\n';
            if constexpr (requires { result.error().Error; })
                std::cerr << result.error().Error.message() << '\n';
            std::abort();
        }
    }

    template <class T, class E>
    T Take(std::expected<T, E> result, std::source_location where = std::source_location::current())
    {
        Check(result, where);
        return std::move(*result);
    }

    Bytes Frame(const io::SExchange& route, std::span<const std::byte> data)
    {
        return Take(io::CopyValue({route.Input.SemanticId,
                                   io::detail::RepresentationId(route.Input.Representation),
                                   Version, Version, data},
                                  route.Input));
    }

    template <class Invoke> void RoundTrips(Invoke invoke)
    {
        const auto verify = [&](const io::SExchange& route, std::span<const std::byte> data)
        {
            auto input = Frame(route, data);
            const auto original = input;
            Bytes output(input.size() + 1, Sentinel);
            Check(Take(invoke(route, input, output)) == input.size());
            Check(output.back() == Sentinel && input == original &&
                  std::ranges::equal(input, std::span{output}.first(input.size())));
            Check(!invoke(route, input, input) && input == original);
        };
        for (auto size : {0U, 1U, 8191U, 8192U})
        {
            verify(Routes[0], Bytes(size, std::byte{0xff}));
            verify(Routes[1], Bytes(size));
        }
        verify(Routes[1], std::array{std::byte{0xc3}, std::byte{0xa9}, std::byte{0}});
        verify(Routes[2], Bytes(2));
        std::array<io::SRecordView, 128> records{};
        records.fill({"0123456789abcdef0123456789abcdef", UINT64_MAX});
        Bytes payload(io::MaximumBatchSize);
        Check(Take(io::EncodeRecords(records, payload)) == payload.size());
        verify(Routes[2], payload);
    }

    void Protocol()
    {
        constexpr char hello[] =
            "UEBF\x00\x01\x00\x00\x00\x00\x00\x54\x00\x1e\x00\x11"
            "\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00"
            "\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00"
            "ue.process.bounded_interactionue.boundary.bytes\x01\x00\x00\x00\x00\x00\x00\x00\x00";
        const auto golden = std::as_bytes(std::span{hello}.first(sizeof(hello) - 1));
        Bytes output(golden.size());
        Check(Take(io::protocol::EncodeRequest(0, 0, {}, output)) == golden.size());
        Check(std::ranges::equal(output, golden) && !wire::DecodeMessage(output));
        Check(!io::protocol::DecodeReply(output, 0));
        Check(!io::protocol::EncodeRequest(1, 64, golden, output));
        const auto inner = Frame(Routes[0], {});
        Bytes payload(9);
        payload.front() = std::byte{6};
        payload[8] = std::byte{1};
        payload.insert(payload.end(), inner.begin(), inner.end());
        Bytes reply(256);
        reply.resize(Take(ue::boundary::EncodeFrame(
            {io::protocol::Identity, ue::boundary::BytesRepresentation, Version, Version, payload},
            reply)));
        Check(io::protocol::DecodeReply(reply, 1));
        for (std::size_t n = 0; n < reply.size(); ++n)
            Check(!io::protocol::DecodeReply(std::span{reply}.first(n), 1));
        Check(!io::protocol::DecodeReply(reply, 2));
        reply.push_back(Sentinel);
        Check(!io::protocol::DecodeReply(reply, 1));
        Bytes catalog(2 + wire::DescriptionSize);
        catalog[1] = std::byte{1};
        auto item = std::span{catalog}.subspan(2);
        Check(wire::EncodeDescription({wire::EProfile::Scalar, Version, Version, "sample.bytes",
                                       "sample.echo", "sample.bytes"},
                                      item));
        Check(!io::protocol::BindCatalog(catalog, Routes));
        item[0] = std::byte{3};
        Check(io::protocol::BindCatalog(catalog, Routes));
        Check(!wire::DecodeDescription(item));
        const std::array duplicate{Routes[0], Routes[0]};
        Check(!io::protocol::BindCatalog(catalog, duplicate));
        item.back() = Sentinel;
        Check(!io::protocol::BindCatalog(catalog, Routes));
        item.back() = {};
        const Bytes copy(item.begin(), item.end());
        catalog.insert(catalog.end(), copy.begin(), copy.end());
        catalog[1] = std::byte{2};
        Check(!io::protocol::BindCatalog(catalog, Routes));
        catalog[1] = std::byte{65};
        Check(!io::protocol::BindCatalog(catalog, Routes));
    }

    bool Permit(const io::SNativeExchangeSource& source, const io::SExchange*,
                void* context) noexcept
    {
        return source.Instance.get() == context;
    }

    void Native()
    {
        auto calls = std::make_shared<std::uint32_t>(0);
        const io::SNativeExchangePolicy policy{&Permit, calls.get()};
        io::SNativeExchangeSource source{calls, &ue_extension_bounded_query,
                                         &ue_extension_bounded_describe,
                                         &ue_extension_bounded_invoke};
        ue_contribution_query_result result{42, 0, 0, 0};
        Check(source.Query(calls.get(), 2, 0, 16, &result) == UE_ABI_INCOMPATIBLE_VERSION &&
              result.struct_size == 42);
        Check(source.Query(calls.get(), 1, 0, 15, &result) == UE_ABI_INSUFFICIENT_CAPACITY &&
              result.struct_size == 42);
        Check(!io::NativeExchange::Open(source, Routes, {}));
        auto wrong = Routes;
        wrong[2].Identity.ContractVersion.Major = 2;
        Check(!io::NativeExchange::Open(source, wrong, policy));
        auto missing = source;
        missing.Describe = nullptr;
        Check(!io::NativeExchange::Open(missing, Routes, policy));
        auto owner = Take(io::NativeExchange::Open(source, Routes, policy));
        auto input = Frame(Routes[0], Bytes(1, Sentinel));
        Bytes output(input.size(), Sentinel);
        const auto original = output;
        Check(!owner->Invoke(Routes[0], input, output, {}));
        Check(!owner->Invoke(wrong[0], input, output, policy));
        Check(!owner->Invoke(Routes[1], input, output, policy));
        Check(!owner->Invoke(Routes[0], std::span{input}.first(input.size() - 1), output, policy));
        Check(!owner->Invoke(Routes[0], input, input, policy));
        Check(*calls == 0 && output == original);
        const auto small =
            owner->Invoke(Routes[0], input, std::span{output}.first(output.size() - 1), policy);
        Check(!small && small.error().Called &&
              small.error().Status == UE_ABI_INSUFFICIENT_CAPACITY && *calls == 1 &&
              output == original);
        RoundTrips([&](const auto& route, auto& in, auto& out)
                   { return owner->Invoke(route, in, out, policy); });
        Check(*calls == 12);
        auto faulty = source;
        faulty.Invoke = [](void*, std::uint32_t, const std::uint8_t*, std::uint32_t,
                           std::uint8_t* out, std::uint32_t cap,
                           std::uint32_t* written) noexcept -> ue_abi_status
        {
            out[0] = 0;
            *written = cap + 1;
            return UE_ABI_OK;
        };
        auto bad = Take(io::NativeExchange::Open(faulty, Routes, policy));
        Check(!bad->Invoke(Routes[0], input, output, policy) && output == original);
        faulty.Invoke = [](void*, std::uint32_t, const std::uint8_t*, std::uint32_t,
                           std::uint8_t* out, std::uint32_t,
                           std::uint32_t* written) noexcept -> ue_abi_status
        {
            out[0] = 0;
            *written = 1;
            return UE_ABI_OK;
        };
        bad = Take(io::NativeExchange::Open(faulty, Routes, policy));
        Check(!bad->Invoke(Routes[0], input, output, policy) && output == original);
        std::weak_ptr<void> weak = calls;
        calls.reset();
        source.Instance.reset();
        missing.Instance.reset();
        faulty.Instance.reset();
        bad.reset();
        Check(!weak.expired() && owner->Invoke(Routes[0], input, output, policy));
        owner.reset();
        Check(weak.expired());
    }

    bool Allow(const process::SProcessSpecification& spec, process::EProcessAdmissionPhase,
               void* context) noexcept
    {
        return context && spec.Executable == *static_cast<std::filesystem::path*>(context);
    }

    bool Transfer(const process::SProcessSpecification& spec,
                  const ue::boundary::LocalEndpoint& endpoint, void* context) noexcept
    {
        return endpoint.HasValue() &&
               Allow(spec, process::EProcessAdmissionPhase::EndpointTransfer, context);
    }

    bool Authorize(const process::ExternalProcess& child,
                   const ue::information::ExtensionId& origin, const io::SExchange* selected,
                   void* context) noexcept
    {
        return child.Id() && origin.Text() == "sample.external" &&
               (!selected || selected == context);
    }

    process::SInteractionControl Control()
    {
        return {{}, ue::execution::MonotonicClock::now() + std::chrono::seconds{15}};
    }

    auto Open(std::filesystem::path& path, const char* mode, bool transfer = true)
    {
        const process::SProcessPolicy policy{&Allow, &Allow, &Allow, &path};
        auto prepared = Take(process::PreparedProcess::Prepare(
            {path, std::filesystem::current_path(), {mode}, {}}, policy));
        return io::ExternalExchange::Open(
            std::move(prepared), Take(ue::information::ExtensionId::Parse("sample.external")),
            Routes, policy, {transfer ? &Transfer : nullptr, &path}, {&Authorize, nullptr},
            Control());
    }

    void External(std::filesystem::path path)
    {
        const auto refused = Open(path, "good", false);
        Check(!refused && !refused.error().NativeCodeMayHaveRun);
        for (auto mode : {"version", "profile"})
        {
            auto invalid = Open(path, mode);
            Check(!invalid && invalid.error().NativeCodeMayHaveRun &&
                  !invalid.error().CleanupError);
        }
        const auto& route = Routes[0];
        const io::SExchangePolicy policy{&Authorize, const_cast<io::SExchange*>(&route)};
        const auto input = Frame(route, Bytes(2));
        Bytes output(input.size(), Sentinel);
        const auto untouched = output;
        auto owner = Take(Open(path, "fragment"));
        std::stop_source stop;
        stop.request_stop();
        for (auto control :
             {process::SInteractionControl{stop.get_token(), {}},
              process::SInteractionControl{{}, ue::execution::MonotonicClock::now()}})
        {
            const auto result = owner->Invoke(route, input, output, policy, control);
            Check(!result && result.error().Outcome == Outcome::NotDispatched);
        }
        Check(!owner->Invoke(route, input, output, {}, Control()));
        Check(!owner->Invoke(route, input, output, {&Authorize, nullptr}, Control()));
        Check(!owner->Invoke(Routes[1], input, output, policy, Control()));
        const auto reenter = [](const process::ExternalProcess&,
                                const ue::information::ExtensionId&, const io::SExchange*,
                                void* context) noexcept
        {
            const auto closed = static_cast<io::ExternalExchange*>(context)->Close();
            Check(!closed && closed.error() == std::errc::device_or_resource_busy);
            return false;
        };
        Check(!owner->Invoke(route, input, output, {reenter, owner.get()}, Control()));
        Check(output == untouched && owner->IsActive());
        RoundTrips(
            [&](const auto& entry, auto& in, auto& out)
            {
                return owner->Invoke(entry, in, out,
                                     {&Authorize, const_cast<io::SExchange*>(&entry)}, Control());
            });
        const auto small =
            owner->Invoke(route, input, std::span{output}.first(1), policy, Control());
        Check(!small && small.error().Outcome == Outcome::ConfirmedSuccess && output == untouched);
        Check(owner->Close() && !owner->ProcessId() && owner->Close());
        for (auto mode : {"exit", "truncated", "stale", "effect", "failure", "wrong"})
        {
            owner = Take(Open(path, mode));
            const auto result = owner->Invoke(route, input, output, policy, Control());
            Check(!result && output == untouched);
            const auto expected = std::string_view{mode} == "failure" ? Outcome::ConfirmedFailure
                                  : std::string_view{mode} == "wrong" ? Outcome::ConfirmedSuccess
                                                                      : Outcome::Indeterminate;
            Check(result.error().Outcome == expected &&
                  owner->IsActive() == (expected == Outcome::ConfirmedFailure));
            if (expected == Outcome::ConfirmedFailure)
                Check(result.error().Remote == wire::ERemoteFailure::InvalidInput);
            else
                Check(!owner->Invoke(route, input, output, policy, Control()));
            if (std::string_view{mode} == "exit")
            {
                auto exit = Take(owner->WaitExit(Control().Deadline));
                Check(exit && exit->Value == 0);
            }
            Check(owner->Close() && !owner->ProcessId());
        }
    }

    template <class Operation> std::uint64_t Measure(Operation operation)
    {
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            operation();
        }
        return stats.Allocations;
#else
        const auto start = std::chrono::steady_clock::now();
        operation();
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                              std::chrono::steady_clock::now() - start)
                                              .count());
#endif
    }

    void Compare(std::filesystem::path path)
    {
        constexpr std::size_t repetitions = 32;
        constexpr std::size_t samples = 15;
        const auto& route = Routes[0];
        auto input = Frame(route, Bytes(io::MaximumValueSize, Sentinel));
        Bytes output(input.size());
        auto instance = std::make_shared<std::uint32_t>(0);
        const io::SNativeExchangePolicy nativePolicy{&Permit, instance.get()};
        const io::SExchangePolicy policy{&Authorize, const_cast<io::SExchange*>(&route)};
        const io::SNativeExchangeSource source{instance, &ue_extension_bounded_query,
                                               &ue_extension_bounded_describe,
                                               &ue_extension_bounded_invoke};
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        // The catalog reply is smaller than the first maximum result. Fail
        // the growth of the receive buffer after the request was sent.
        auto failed = Take(Open(path, "good"));
        ue::benchmarks::SAllocationStats failure{};
        failure.FailOnAttempt = 1;
        {
            const ue::benchmarks::AllocationScope tracking{failure};
            const auto response = failed->Invoke(route, input, output, policy, Control());
            Check(!response && response.error().Error == std::errc::not_enough_memory &&
                  response.error().Outcome == Outcome::Indeterminate);
        }
        Check(failure.InjectedFailures == 1 && !failed->IsActive() &&
              std::ranges::all_of(output, [](auto b) { return b == std::byte{}; }));
        Check(failed->Close());
#endif
        std::array<std::array<std::uint64_t, samples>, 7> costs{};
        for (std::size_t sample = 0; sample <= samples; ++sample)
        {
            std::unique_ptr<io::NativeExchange> native;
            std::unique_ptr<io::ExternalExchange> child;
            const auto record = [&](std::size_t column, auto operation)
            {
                const auto cost = Measure(operation);
                if (sample != 0)
                    costs[column][sample - 1] = cost;
            };
            record(0,
                   [&] { native = Take(io::NativeExchange::Open(source, Routes, nativePolicy)); });
            record(1, [&] { child = Take(Open(path, "good")); });
            const auto control = Control();
            const auto run = [&](std::size_t role)
            {
                for (std::size_t i = 0; i < repetitions; ++i)
                {
                    input.back() = static_cast<std::byte>(i);
                    if (role == 0)
                    {
                        Check(io::InspectValue(input, route.Input));
                        std::uint32_t written = 0;
                        Check(source.Invoke(instance.get(), 0,
                                            reinterpret_cast<const std::uint8_t*>(input.data()),
                                            static_cast<std::uint32_t>(input.size()),
                                            reinterpret_cast<std::uint8_t*>(output.data()),
                                            static_cast<std::uint32_t>(output.size()),
                                            &written) == UE_ABI_OK &&
                              written == output.size());
                        Check(io::InspectValue(output, route.Output));
                    }
                    else if (role == 1)
                    {
                        Check(Take(native->Invoke(route, input, output, nativePolicy)) ==
                              input.size());
                    }
                    else
                    {
                        Check(Take(child->Invoke(route, input, output, policy, control)) ==
                              input.size());
                    }
                    Check(input == output);
                }
            };
            // Warm the transport receive buffer before steady-state sampling.
            Check(Take(child->Invoke(route, input, output, policy, control)) == input.size() &&
                  input == output);
            for (std::size_t index = 0; index < 3; ++index)
            {
                const auto role = sample % 2 ? index : 2 - index;
                record(2 + role, [&] { run(role); });
            }
            record(5, [&] { native.reset(); });
            record(6,
                   [&]
                   {
                       Check(child->Close());
                       child.reset();
                   });
        }
        std::cout << "Bounded exchange 8192 B, 15 paired samples, 32 calls per batch. Medians ("
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
                  << "host C++ allocations"
#else
                  << "ns"
#endif
                  << ") native setup, child setup, direct C, native, Rust child, native cleanup, "
                     "child cleanup:";
        for (auto& column : costs)
        {
            std::ranges::sort(column);
            std::cout << ' ' << column[samples / 2];
        }
        std::cout << '\n';
    }
} // namespace

int main(int argc, char** argv)
{
    Check(argc == 1 || argc == 2);
    Protocol();
    Native();
    std::cout << "Bounded protocol and C11 producer passed\n";
    if (argc == 2)
    {
        External(std::filesystem::absolute(argv[1]));
        Compare(std::filesystem::absolute(argv[1]));
        std::cout << "Independent Rust producer, denial, peer faults and cleanup passed\n";
    }
}
