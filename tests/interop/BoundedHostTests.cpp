#include "../../app/host/BoundedRun.hpp"
#include "../../app/host/Commands.hpp"

#if defined(UE_ALLOCATION_FAILURE_INJECTION)
#include "AllocationTracking.hpp"
#endif
#include <ue/extension/ExtensionLoading.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <source_location>

namespace
{
    namespace host = ue::host;
    namespace io = ue::interop;
    namespace proc = ue::process;
    using host::EBoundedRoute;
    using ue::SVersion;
    using ue::TResult;
    constexpr SVersion V{1, 0, 0};

    template <class T>
    void Check(const T& result, std::source_location where = std::source_location::current())
    {
        if (!result)
        {
            std::cerr << "Bounded host check failed at " << where.line() << '\n';
            std::abort();
        }
    }

    template <class T, class E>
    T Take(std::expected<T, E> result, std::source_location where = std::source_location::current())
    {
        Check(result, where);
        return std::move(*result);
    }

    constexpr io::SExchange Echo(std::string_view name, io::ERepresentation representation)
    {
        const io::SExpectedValue type{name, V, representation, V};
        return {{name, V, "sample.echo", name, V}, type, type};
    }

    constexpr std::array Routes{Echo("sample.bytes", io::ERepresentation::Bytes),
                                Echo("sample.text", io::ERepresentation::Utf8),
                                Echo("sample.addends", io::ERepresentation::KeyedUInt64)};
    constexpr io::SExchange Group{{"sample.group", V, "sample.wasm", "sample.grouping", V},
                                  {"sample.addends", V, io::ERepresentation::KeyedUInt64, V},
                                  {"sample.grouped", V, io::ERepresentation::KeyedUInt64, V}};
    constexpr ue::information::SConversionGuarantees Lossless{
        ue::information::EConversionPreservation::Lossless,
        ue::information::EConversionReversibility::Reversible};
    constexpr std::array Adapters{
        io::SAdapterDefinition{{"sample.identity", V, Routes[0].Input, Routes[0].Input},
                               io::EAdapterOperation::Identity,
                               Lossless},
        io::SAdapterDefinition{{"sample.identity", V, Group.Input, Group.Input},
                               io::EAdapterOperation::Identity,
                               Lossless}};

    host::SDeadline Deadline()
    {
        return {host::Clock::now() + std::chrono::seconds{15}};
    }

    host::SBoundedInput Frame(io::SExpectedValue type, std::span<const std::byte> payload)
    {
        host::SBoundedInput value;
        value.Size = Take(
            io::EncodeValue({type.SemanticId, io::detail::RepresentationId(type.Representation),
                             type.SemanticVersion, type.RepresentationVersion, payload},
                            type, value.Bytes));
        return value;
    }

    host::SBoundedInput Records(io::SExpectedValue type, std::span<const io::SRecordView> rows)
    {
        std::array<std::byte, io::MaximumBatchSize> body{};
        const auto size = Take(io::EncodeRecords(rows, body));
        return Frame(type, std::span{body}.first(size));
    }

    std::string Digest(const std::filesystem::path& path)
    {
        const auto size = std::filesystem::file_size(path);
        Check(size && size <= ue::extension::MaxNativeArtifactBytes);
        ue::extension::LoaderBytes bytes(static_cast<std::size_t>(size));
        std::ifstream in(path, std::ios::binary);
        Check(in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)));
        Check(in.peek() == std::char_traits<char>::eof() && !in.bad());
        const auto hash = Take(ue::extension::detail::HashLoaderArtifact(bytes));
        return {hash.data(), hash.size()};
    }

    bool Contains(std::span<const io::SExchange> offers, const io::SExchange* selected) noexcept
    {
        return selected && std::ranges::any_of(offers, [&](const io::SExchange& offer)
                                               { return &offer == selected; });
    }

    struct Fixture
    {
        std::shared_ptr<std::uint32_t> Instance;
        std::size_t Acquires = 0;
        std::size_t Releases = 0;
        std::size_t ExternalChecks = 0;
        std::size_t WasmChecks = 0;
        bool Allow = true;
        bool DenyWasm = false;
        bool RevokeNative = false;
        bool LateExternal = false;
        bool CleanupFails = false;
        proc::SProcessSpecification ExternalSpec;
        io::SWasmDeployment Deployment;
        proc::SProcessSpecification WasmSpec;
        host::SBoundedNative Native;
        host::SBoundedExternal External;
        host::SBoundedWasm Wasm;
        std::array<host::SBoundedMember, 3> Members;

        Fixture()
            : Native{&Acquire, &Release, {&NativeAuthority, this}, this},
              External{&ExternalSpec,
                       Take(ue::information::ExtensionId::Parse("sample.external")),
                       {&ProcessAuthority, &ProcessAuthority, &ProcessAuthority, &ExternalSpec},
                       {&Transfer, &ExternalSpec},
                       {&ExternalAuthority, this}},
              Wasm{&Deployment,
                   {&WasmAuthority, this},
                   {&ProcessAuthority, &ProcessAuthority, &ProcessAuthority, &WasmSpec},
                   {&Transfer, &WasmSpec}},
              Members{host::SBoundedMember{EBoundedRoute::Native, "sample.native", Routes, &Native},
                      host::SBoundedMember{EBoundedRoute::External, "sample.external", Routes,
                                           nullptr, &External},
                      host::SBoundedMember{EBoundedRoute::Wasm, "ue.wasm", std::span{&Group, 1},
                                           nullptr, nullptr, &Wasm}}
        {
        }

        void Configure(std::filesystem::path producer, std::string producerDigest,
                       std::filesystem::path worker, std::string workerDigest,
                       std::string moduleDigest)
        {
            producer = std::filesystem::absolute(producer);
            worker = std::filesystem::absolute(worker);
            Check(Digest(producer) == producerDigest && Digest(worker) == workerDigest);
            Check(ue::extension::IsSha256Hex(moduleDigest));
            const auto directory = std::filesystem::current_path();
            ExternalSpec = {std::move(producer), directory, {"host_good"}, {}};
            Deployment = {std::move(worker), directory, std::move(workerDigest),
                          std::move(moduleDigest)};
            WasmSpec = {Deployment.Worker, directory, {Deployment.ModuleDigest}, {}};
        }

        host::SBoundedProfile Profile(bool mixed) noexcept
        {
            return {"sample.host",
                    std::span{Members}.first(mixed ? 3 : 1),
                    Adapters,
                    {&Command, &Plan, &Offer, &Adapter, this}};
        }

        static TResult<io::SNativeExchangeSource> Acquire(void* context) noexcept
        {
            auto& self = *static_cast<Fixture*>(context);
            if (self.Instance)
                return io::detail::Invalid();
            try
            {
                self.Instance = std::make_shared<std::uint32_t>(0);
                ++self.Acquires;
                return io::SNativeExchangeSource{self.Instance, &ue_extension_bounded_query,
                                                 &ue_extension_bounded_describe,
                                                 &ue_extension_bounded_invoke};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        static TResult<void> Release(void* context) noexcept
        {
            auto& self = *static_cast<Fixture*>(context);
            if (!self.Instance || self.Instance.use_count() != 1)
                return io::detail::Invalid();
            self.Instance.reset();
            ++self.Releases;
            if (self.CleanupFails)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return {};
        }

        static bool NativeAuthority(const io::SNativeExchangeSource& source,
                                    const io::SExchange* selected, void* context) noexcept
        {
            const auto& self = *static_cast<Fixture*>(context);
            return source.Instance.get() == self.Instance.get() &&
                   (!selected ||
                    (Contains(Routes, selected) && (!self.RevokeNative || *self.Instance == 0)));
        }

        static bool ProcessAuthority(const proc::SProcessSpecification& spec,
                                     proc::EProcessAdmissionPhase, void* context) noexcept
        {
            const auto& exact = *static_cast<proc::SProcessSpecification*>(context);
            return spec.Executable == exact.Executable &&
                   spec.WorkingDirectory == exact.WorkingDirectory &&
                   spec.Arguments == exact.Arguments && spec.Environment.empty();
        }

        static bool Transfer(const proc::SProcessSpecification& spec,
                             const ue::boundary::LocalEndpoint& endpoint, void* context) noexcept
        {
            return endpoint.HasValue() &&
                   ProcessAuthority(spec, proc::EProcessAdmissionPhase::EndpointTransfer, context);
        }

        static bool ExternalAuthority(const proc::ExternalProcess& child,
                                      const ue::information::ExtensionId& origin,
                                      const io::SExchange* selected, void* context) noexcept
        {
            auto& self = *static_cast<Fixture*>(context);
            ++self.ExternalChecks;
            return child.Id() && origin.Text() == "sample.external" &&
                   (!selected || (Contains(Routes, selected) &&
                                  (!self.LateExternal || !self.Instance || *self.Instance == 0)));
        }

        static bool WasmAuthority(const io::SWasmDeployment& deployment,
                                  const io::SExchange& selected, const proc::ExternalProcess* child,
                                  void* context) noexcept
        {
            auto& self = *static_cast<Fixture*>(context);
            ++self.WasmChecks;
            const auto& exact = self.Deployment;
            return &selected == &Group && (!child || child->Id()) &&
                   deployment.Worker == exact.Worker && deployment.Directory == exact.Directory &&
                   deployment.WorkerDigest == exact.WorkerDigest &&
                   deployment.ModuleDigest == exact.ModuleDigest;
        }

        static bool Command(bool, void* context) noexcept
        {
            return static_cast<Fixture*>(context)->Allow;
        }

        static bool Plan(const host::SBoundedPlan& plan, void*) noexcept
        {
            return plan.Id.Text() == "sample.plan" && io::detail::EqualVersion(plan.Version, V);
        }

        static bool Offer(const host::SBoundedMember& member, const io::SExchange& offer,
                          void* context) noexcept
        {
            const auto& self = *static_cast<Fixture*>(context);
            return Contains(member.Offers, &offer) &&
                   (!self.DenyWasm || member.Route != EBoundedRoute::Wasm);
        }

        static bool Adapter(const io::SAdapterDefinition& adapter, void*) noexcept
        {
            return &adapter == &Adapters[0] || &adapter == &Adapters[1];
        }
    };

    std::string Port(std::string_view previous)
    {
        return previous.empty()
                   ? R"({"input":"input"})"
                   : R"({"node":")" + std::string{previous} + R"(","output":"output"})";
    }

    std::string OfferNode(std::string_view name, std::string_view route, const io::SExchange& offer,
                          std::string_view previous)
    {
        return R"({"name":")" + std::string{name} + R"(","route":")" + std::string{route} +
               R"(","contribution":{"id":")" + std::string{offer.Identity.Id} +
               R"(","version":"1.0.0"},"contract":{"id":")" + std::string{offer.Identity.Contract} +
               R"(","version":"1.0.0"},"inputs":{"input":)" + Port(previous) + "}}";
    }

    std::string Association(io::SExpectedValue value)
    {
        return R"({"semantic":")" + std::string{value.SemanticId} +
               R"(","semantic_version":"1.0.0","representation":")" +
               std::string{io::detail::RepresentationId(value.Representation)} +
               R"(","representation_version":"1.0.0"})";
    }

    std::string AdapterNode(io::SExpectedValue type)
    {
        return R"({"name":"adapt","adapter":{"id":"sample.identity","version":"1.0.0","source":)" +
               Association(type) + R"(,"target":)" + Association(type) +
               R"(,"preservation":"lossless"},"inputs":{"input":{"node":"first","output":"output"}}})";
    }

    std::string PlanText(std::string nodes, std::string_view last)
    {
        return R"({"schema":2,"plan":{"id":"sample.plan","version":"1.0.0"},"entry":"run",)"
               R"("definitions":[{"name":"run","kind":"sequence","nodes":[)" +
               nodes + R"(],"outputs":{"output":)" + Port(last) + "}}]}";
    }

    host::SBoundedPlan MakePlan(bool mixed)
    {
        const auto& type = mixed ? Routes[2] : Routes[0];
        auto nodes = OfferNode("first", "native", type, "") + "," + AdapterNode(type.Input) + "," +
                     OfferNode("second", mixed ? "external" : "native", type, "adapt");
        if (mixed)
            nodes += "," + OfferNode("group", "wasm", Group, "second");
        return Take(host::ParseBoundedPlan(PlanText(std::move(nodes), mixed ? "group" : "second")));
    }

    void NativeTests(Fixture& fixture)
    {
        const auto profile = fixture.Profile(false);
        const auto plan = MakePlan(false);
        const auto selected = Take(host::SelectBoundedPlan(profile, plan, 64));
        Check(selected.Count == 3 && selected.MemberCount == 1 &&
              selected.Budget.Operations() == 3 && !fixture.Acquires);
        auto incompatible = Take(
            host::ParseBoundedPlan(PlanText(OfferNode("first", "native", Routes[0], "") + "," +
                                                OfferNode("second", "native", Routes[1], "first"),
                                            "second")));
        Check(!host::SelectBoundedPlan(profile, incompatible, 64));
        incompatible.Definitions[0].Nodes[1].Offer->Offer.ContractVersion.Major = 2;
        Check(!host::SelectBoundedPlan(profile, incompatible, 64) && !fixture.Acquires);
        std::array duplicate{fixture.Members[0], fixture.Members[0]};
        auto ambiguous = profile;
        ambiguous.Members = duplicate;
        const auto refused = host::SelectBoundedPlan(ambiguous, plan, 64);
        Check(!refused && refused.error() == host::ECode::Ambiguous && !fixture.Acquires);

        const auto initial = Frame(Routes[0].Input, std::array{std::byte{0}, std::byte{255}});
        auto input = initial;
        fixture.Allow = false;
        auto outcome = host::RunBounded(profile, selected, &plan, input, Deadline());
        Check(outcome.Code == host::ECode::Denied && !outcome.HasOutput && !fixture.Acquires &&
              !input.Size);
        fixture.Allow = true;
        input = Frame(Routes[1].Input, {});
        outcome = host::RunBounded(profile, selected, &plan, input, Deadline());
        Check(outcome.Code == host::ECode::InvalidRequest && !fixture.Acquires && !input.Size);
        input = initial;
        std::stop_source stop;
        stop.request_stop();
        outcome = host::RunBounded(profile, selected, &plan, input, Deadline(), stop.get_token());
        Check(outcome.Cancelled && !outcome.HasOutput && !fixture.Acquires);
        input = initial;
        outcome =
            host::RunBounded(profile, selected, &plan, input, {host::Clock::time_point::min()});
        Check(outcome.DeadlineExpired && !outcome.HasOutput && !fixture.Acquires);

        input = initial;
        outcome = host::RunBounded(profile, selected, &plan, input, Deadline());
        Check(outcome.HasOutput && outcome.Completed == 3 && outcome.NativeCalls == 2 &&
              outcome.Cleanup == host::ECleanup::Complete && fixture.Acquires == 1 &&
              fixture.Releases == 1 && !fixture.Instance &&
              std::ranges::equal(initial.Frame(), input.Frame()));

        fixture.RevokeNative = true;
        input = initial;
        outcome = host::RunBounded(profile, selected, &plan, input, Deadline());
        Check(outcome.Code == host::ECode::Denied && outcome.Completed == 2 &&
              outcome.NativeCalls == 1 && !outcome.HasOutput && !input.Size &&
              fixture.Acquires == fixture.Releases);
        fixture.RevokeNative = false;
        fixture.CleanupFails = true;
        input = initial;
        outcome = host::RunBounded(profile, selected, &plan, input, Deadline());
        Check(outcome.Code == host::ECode::CleanupFailed &&
              outcome.Cleanup == host::ECleanup::Unconfirmed && outcome.Completed == 3 &&
              !outcome.HasOutput && !input.Size && fixture.Acquires == fixture.Releases);
        fixture.CleanupFails = false;

        // A declared but unadvertised leaf must be refused during staging,
        // before any selected producer invocation (even an earlier leaf).
        auto extra = Echo("sample.absent", io::ERepresentation::Bytes);
        extra.Input = Routes[0].Input;
        extra.Output = Routes[0].Output;
        const std::array offers{Routes[0], Routes[1], Routes[2], extra};
        auto member = fixture.Members[0];
        member.Offers = offers;
        auto partial = profile;
        partial.Members = std::span{&member, 1};
        const auto missing =
            Take(host::ParseBoundedPlan(PlanText(OfferNode("first", "native", Routes[0], "") + "," +
                                                     OfferNode("second", "native", extra, "first"),
                                                 "second")));
        const auto missingSelection = Take(host::SelectBoundedPlan(partial, missing, 64));
        input = initial;
        outcome = host::RunBounded(partial, missingSelection, &missing, input, Deadline());
        Check(outcome.Code == host::ECode::Incompatible && outcome.NativeCalls == 0 &&
              !outcome.HasOutput && !input.Size && fixture.Acquires == fixture.Releases);
    }

    void MixedTests(Fixture& fixture)
    {
        const auto profile = fixture.Profile(true);
        const auto plan = MakePlan(true);
        const auto selection = Take(host::SelectBoundedPlan(profile, plan, 64));
        Check(selection.Count == 4 && selection.MemberCount == 3);
        const auto initial =
            Records(Group.Input, std::array<io::SRecordView, 3>{{{"z", 12}, {"a", 3}, {"z", 8}}});
        const auto expected =
            Records(Group.Output, std::array<io::SRecordView, 2>{{{"z", 20}, {"a", 3}}});
        auto input = initial;
        const auto before = fixture.Acquires;
        fixture.DenyWasm = true;
        auto result = host::RunBounded(profile, selection, &plan, input, Deadline());
        Check(result.Code == host::ECode::Denied && !result.NativeCodeMayHaveRun &&
              !result.ExternalCodeMayHaveRun && fixture.Acquires == before && !input.Size);
        fixture.DenyWasm = false;
        input = initial;
        result = host::RunBounded(profile, selection, &plan, input, Deadline());
        Check(result.HasOutput && result.Completed == 4 && result.NativeCalls == 1 &&
              result.External.ConfirmedSuccess == 2 && result.Cleanup == host::ECleanup::Complete &&
              std::ranges::equal(input.Frame(), expected.Frame()) &&
              fixture.Acquires == fixture.Releases);

        fixture.LateExternal = true;
        input = initial;
        result = host::RunBounded(profile, selection, &plan, input, Deadline());
        Check(result.Code == host::ECode::Denied && result.Completed == 2 &&
              result.External.NotDispatched == 1 && result.NativeCalls == 1 && !input.Size &&
              result.Cleanup == host::ECleanup::Complete);
        fixture.LateExternal = false;
        for (const std::string_view mode : {"host_exit", "host_failure", "host_wrong"})
        {
            fixture.ExternalSpec.Arguments = {std::string{mode}};
            input = initial;
            result = host::RunBounded(profile, selection, &plan, input, Deadline());
            Check(!result.HasOutput && !input.Size && result.Completed == 2 &&
                  result.Cleanup == host::ECleanup::Complete &&
                  fixture.Acquires == fixture.Releases);
            if (mode == "host_exit")
                Check(result.External.Indeterminate == 1);
            else if (mode == "host_failure")
                Check(result.External.ConfirmedFailure == 1);
            else
                Check(result.External.ConfirmedSuccess == 1 &&
                      result.Code == host::ECode::InvalidOutput);
        }
        fixture.ExternalSpec.Arguments = {"host_good"};
        input = Records(Group.Input, std::array<io::SRecordView, 2>{{{"x", UINT64_MAX}, {"x", 1}}});
        result = host::RunBounded(profile, selection, &plan, input, Deadline());
        Check(!result.HasOutput && !input.Size && result.Completed == 3 &&
              result.External.ConfirmedSuccess == 1 && result.External.ConfirmedFailure == 1 &&
              result.Cleanup == host::ECleanup::Complete);
    }

    host::SBoundedInput Reference(const host::SBoundedInput& input)
    {
        const auto frame = Take(io::InspectValue(input.Frame(), Group.Input));
        std::array<io::SRecordView, io::MaximumRecordCount> rows{};
        std::array<io::SRecordView, io::MaximumRecordCount> grouped{};
        const auto count = Take(io::DecodeRecords(frame.Payload, rows));
        std::size_t used = 0;
        for (const auto& row : std::span{rows}.first(count))
        {
            auto entries = std::span{grouped}.first(used);
            auto found = std::ranges::find_if(entries, [&](const auto& entry)
                                              { return entry.Key == row.Key; });
            if (found == entries.end())
                grouped[used++] = row;
            else
            {
                Check(row.Value <= UINT64_MAX - found->Value);
                found->Value += row.Value;
            }
        }
        return Records(Group.Output, std::span{grouped}.first(used));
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
        const auto start = host::Clock::now();
        operation();
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(host::Clock::now() - start)
                .count());
#endif
    }

    void Compare(Fixture& fixture)
    {
        constexpr std::size_t samples = 15;
        const auto profile = fixture.Profile(true);
        const auto plan = MakePlan(true);
        std::array<std::string, 64> keys;
        std::array<io::SRecordView, 128> rows{};
        std::array<io::SRecordView, 64> grouped{};
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            keys[i] = std::to_string(i);
            rows[i] = {keys[i], 1};
            rows[i + keys.size()] = rows[i];
            grouped[i] = {keys[i], 2};
        }
        const auto initial = Records(Group.Input, rows);
        const auto expected = Records(Group.Output, grouped);
        std::array<std::array<std::uint64_t, samples>, 3> results{};
        for (std::size_t sample = 0; sample <= samples; ++sample)
        {
            host::SBoundedSelection selection;
            const auto setup =
                Measure([&] { selection = Take(host::SelectBoundedPlan(profile, plan, 64)); });
            if (sample)
                results[0][sample - 1] = setup;
            for (const bool mixed : {sample % 2 == 0, sample % 2 != 0})
            {
                auto value = initial;
                const auto cost = Measure(
                    [&]
                    {
                        if (mixed)
                        {
                            const auto result =
                                host::RunBounded(profile, selection, &plan, value, Deadline());
                            Check(result.HasOutput && result.Completed == 4);
                        }
                        else
                            value = Reference(initial);
                        Check(std::ranges::equal(value.Frame(), expected.Frame()));
                    });
                if (sample)
                    results[mixed ? 2 : 1][sample - 1] = cost;
            }
        }
        std::cout << "Bounded host 128 rows, 15 paired commands, medians ("
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
                  << "host C++ allocations"
#else
                  << "ns"
#endif
                  << ") passive selection, direct grouping, complete mixed command:";
        for (auto& column : results)
        {
            std::ranges::sort(column);
            std::cout << ' ' << column[samples / 2];
        }
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        Check(results[0][7] == 0 && results[1][7] == 0 && results[2][7] > 0);
#endif
        std::cout << '\n';
    }
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Fixture fixture;
    if (argc == 1)
    {
        NativeTests(fixture);
        return EXIT_SUCCESS;
    }
    Check(argc == 6 || argc >= 8);
    fixture.Configure(std::filesystem::path{argv[1]}, std::filesystem::path{argv[2]}.string(),
                      std::filesystem::path{argv[3]}, std::filesystem::path{argv[4]}.string(),
                      std::filesystem::path{argv[5]}.string());
    if (argc == 6)
    {
        NativeTests(fixture);
        MixedTests(fixture);
        Compare(fixture);
        return EXIT_SUCCESS;
    }
    // Trusted test launcher supplies deployment separately. The ordinary
    // operator parser receives none of the artifact paths or grants.
    const auto mode = std::filesystem::path{argv[6]}.string();
    Check(mode == "allow" || mode == "deny" || mode == "cleanup-fail");
    fixture.Allow = mode != "deny";
    fixture.CleanupFails = mode == "cleanup-fail";
    const auto profile = fixture.Profile(true);
    const auto command = std::filesystem::path{argv[7]};
    const auto result = host::RunHost(argc - 6, argv + 6, {}, {&profile, 1});
    if (command == std::filesystem::path{"validate"} || command == std::filesystem::path{"list"})
        Check(!fixture.Acquires && !fixture.ExternalChecks && !fixture.WasmChecks);
    Check(!fixture.Instance && fixture.Acquires == fixture.Releases);
    return result;
}
