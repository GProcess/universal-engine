#if defined(UE_ALLOCATION_FAILURE_INJECTION)
#include "AllocationTracking.hpp"
#endif
#include "interop/WasmExchange.hpp"

#include <ue/extension/ExtensionLoading.hpp>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <source_location>

namespace
{
    namespace io = ue::interop;
    namespace proc = ue::process;
    using Bytes = std::vector<std::byte>;
    using Outcome = proc::EExternalOutcome;
    constexpr ue::SVersion V{1, 0, 0};
    constexpr auto Records = io::ERepresentation::KeyedUInt64;
    constexpr io::SExchange Group{{"sample.group", V, "sample.wasm", "sample.grouping", V},
                                  {"sample.addends", V, Records, V},
                                  {"sample.grouped", V, Records, V}};

    template <class T>
    void Check(const T& result, std::source_location where = std::source_location::current())
    {
        if (!result)
        {
            std::cerr << "Wasm check failed at " << where.line() << '\n';
            std::abort();
        }
    }

    std::string Digest(const std::filesystem::path& path)
    {
        auto size = std::filesystem::file_size(path);
        Check(size && size <= ue::extension::MaxNativeArtifactBytes);
        ue::extension::LoaderBytes bytes(static_cast<std::size_t>(size));
        std::ifstream in(path, std::ios::binary);
        Check(in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)));
        Check(in.peek() == std::char_traits<char>::eof() && !in.bad());
        auto hash = ue::extension::detail::HashLoaderArtifact(bytes);
        Check(hash);
        return {hash->data(), hash->size()};
    }

    proc::SInteractionControl Control()
    {
        return {{}, ue::execution::MonotonicClock::now() + std::chrono::seconds{15}};
    }

    struct Policy
    {
        io::SWasmDeployment Expected;
        bool Worker = true;
        bool Module = true;
        bool Live = true;
        unsigned Checks = 0;
        static bool Approve(const io::SWasmDeployment& d, const io::SExchange& route,
                            const proc::ExternalProcess* child, void* ctx) noexcept
        {
            auto& self = *static_cast<Policy*>(ctx);
            if (child)
                ++self.Checks;
            return &route == &Group && self.Worker && self.Module && (!child || self.Live) &&
                   d.Worker == self.Expected.Worker && d.Directory == self.Expected.Directory &&
                   d.WorkerDigest == self.Expected.WorkerDigest &&
                   d.ModuleDigest == self.Expected.ModuleDigest;
        }
        static bool Allow(const proc::SProcessSpecification& spec, proc::EProcessAdmissionPhase,
                          void* ctx) noexcept
        {
            const auto& d = static_cast<Policy*>(ctx)->Expected;
            return spec.Executable == d.Worker && spec.WorkingDirectory == d.Directory &&
                   spec.Environment.empty() && spec.Arguments.size() == 1 &&
                   spec.Arguments[0] == d.ModuleDigest;
        }
        static bool Transfer(const proc::SProcessSpecification& spec,
                             const ue::boundary::LocalEndpoint& endpoint, void* ctx) noexcept
        {
            return endpoint.HasValue() &&
                   Allow(spec, proc::EProcessAdmissionPhase::EndpointTransfer, ctx);
        }
        auto Open(const io::SWasmDeployment& d)
        {
            return io::WasmExchange::Open(d, Group, {&Approve, this},
                                          {&Allow, &Allow, &Allow, this}, {&Transfer, this},
                                          Control());
        }
    };
    std::size_t Write(const io::SExpectedValue& type, std::span<const io::SRecordView> rows,
                      std::span<std::byte> out)
    {
        std::array<std::byte, io::MaximumBatchSize> body{};
        auto n = io::EncodeRecords(rows, body);
        Check(n);
        auto size = io::EncodeValue({type.SemanticId, io::detail::RepresentationId(Records), V, V,
                                     std::span{body}.first(*n)},
                                    type, out);
        Check(size);
        return *size;
    }

    Bytes Frame(const io::SExpectedValue& type, std::span<const io::SRecordView> rows)
    {
        Bytes out(io::MaximumFrameSize);
        out.resize(Write(type, rows, out));
        return out;
    }

    void Exercise(Policy& policy)
    {
        const auto& d = policy.Expected;
        auto deny = [&](const auto& candidate)
        {
            auto result = policy.Open(candidate);
            Check(!result && !result.error().NativeCodeMayHaveRun);
        };
        policy.Worker = false;
        deny(d);
        policy.Worker = true;
        policy.Module = false;
        deny(d);
        policy.Module = true;
        auto replaced = d;
        replaced.WorkerDigest = std::string(64, '0');
        deny(replaced);
        replaced = d;
        replaced.ModuleDigest = std::string(64, '0');
        deny(replaced);
        // Simulate a stale pairing. The dedicated child itself refuses this module
        // identity and exits before catalog publication, even under a mistaken grant.
        Policy stale{replaced};
        auto lost = stale.Open(replaced);
        Check(!lost && lost.error().NativeCodeMayHaveRun && !lost.error().CleanupError);
        auto opened = policy.Open(d);
        Check(opened && policy.Checks == 2);
        auto& owner = **opened;
        const auto input =
            Frame(Group.Input, std::array<io::SRecordView, 3>{{{"z", 12}, {"a", 3}, {"z", 8}}});
        const auto expected =
            Frame(Group.Output, std::array<io::SRecordView, 2>{{{"z", 20}, {"a", 3}}});
        Bytes out(input.size(), std::byte{0x5a});
        const auto initial = out;
        policy.Live = false;
        const auto refused = owner.Invoke(input, out, Control());
        Check(!refused && refused.error().Outcome == Outcome::NotDispatched && policy.Checks == 3);
        policy.Live = true;
        std::stop_source stop;
        stop.request_stop();
        for (auto control : {proc::SInteractionControl{stop.get_token(), {}},
                             proc::SInteractionControl{{}, ue::execution::MonotonicClock::now()}})
        {
            auto cancelled = owner.Invoke(input, out, control);
            Check(!cancelled && cancelled.error().Outcome == Outcome::NotDispatched);
        }
        const auto wrong = owner.Invoke(expected, out, Control());
        Check(!wrong && wrong.error().Outcome == Outcome::NotDispatched);
        const auto overflow =
            Frame(Group.Input, std::array<io::SRecordView, 2>{{{"x", UINT64_MAX}, {"x", 1}}});
        const auto failed = owner.Invoke(overflow, out, Control());
        Check(!failed && failed.error().Outcome == Outcome::ConfirmedFailure &&
              failed.error().Error == std::errc::invalid_argument);
        const auto shortResult =
            owner.Invoke(input, std::span{out}.first(expected.size() - 1), Control());
        Check(!shortResult && shortResult.error().Outcome == Outcome::ConfirmedSuccess &&
              out == initial);
        auto ok = owner.Invoke(input, out, Control());
        Check(ok && *ok == expected.size() &&
              std::ranges::equal(expected, std::span{out}.first(*ok)) &&
              out.back() == initial.back());
        Check(owner.Close() && !owner.Active() && owner.Close());
        Check(!owner.Invoke(input, out, Control()));
    }

    std::size_t Reference(const Bytes& frame, Bytes& output)
    {
        auto in = io::InspectValue(frame, Group.Input);
        Check(in);
        std::array<io::SRecordView, 128> rows{};
        const auto count = io::DecodeRecords(in->Payload, rows);
        Check(count);
        std::array<io::SRecordView, 128> groups{};
        std::size_t used = 0;
        for (const auto& row : std::span{rows}.first(*count))
        {
            std::size_t i = 0;
            while (i < used && groups[i].Key != row.Key)
                ++i;
            if (i == used)
                groups[used++] = {row.Key, 0};
            Check(row.Value <= UINT64_MAX - groups[i].Value);
            groups[i].Value += row.Value;
        }
        return Write(Group.Output, std::span{groups}.first(used), output);
    }

    template <class Operation> std::uint64_t Measure(Operation op)
    {
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            op();
        }
        return stats.Allocations;
#else
        const auto start = std::chrono::steady_clock::now();
        op();
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                              std::chrono::steady_clock::now() - start)
                                              .count());
#endif
    }

    void Compare(Policy& policy)
    {
        std::array<io::SRecordView, 128> rows{};
        std::array<io::SRecordView, 64> totals{};
        std::array<std::array<char, 32>, 64> keys{};
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            keys[i].fill('x');
            keys[i].back() = static_cast<char>(i);
            const std::string_view key{keys[i].data(), keys[i].size()};
            rows[i] = {key, 12};
            rows[i + 64] = {key, 8};
            totals[i] = {key, 20};
        }
        const auto input = Frame(Group.Input, rows);
        const auto expected = Frame(Group.Output, totals);
        Bytes out(expected.size());
        std::array<std::array<std::uint64_t, 15>, 4> samples{};
        for (std::size_t i = 0; i <= 15; ++i)
        {
            auto record = [&](std::size_t j, auto op)
            {
                auto cost = Measure(op);
                if (i)
                    samples[j][i - 1] = cost;
            };
            std::unique_ptr<io::WasmExchange> owner;
            record(0,
                   [&]
                   {
                       auto opened = policy.Open(policy.Expected);
                       Check(opened);
                       owner = std::move(*opened);
                   });
            auto control = Control();
            auto run = [&](bool wasm)
            {
                std::ranges::fill(out, std::byte{0xff});
                if (wasm)
                {
                    auto n = owner->Invoke(input, out, control);
                    Check(n && *n == out.size());
                }
                else
                    Check(Reference(input, out) == out.size());
                Check(out == expected);
            };
            run(true);
            for (bool wasm : {i % 2 == 0, i % 2 != 0})
                record(wasm ? 2 : 1,
                       [&]
                       {
                           for (unsigned j = 0; j < 32; ++j)
                               run(wasm);
                       });
            record(3,
                   [&]
                   {
                       Check(owner->Close());
                       owner.reset();
                   });
        }
        std::cout << "Wasm grouping 128 rows, 15 pairs of 32 calls, medians ("
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
                  << "host C++ allocations"
#else
                  << "ns"
#endif
                  << ") setup, direct, worker, cleanup:";
        for (auto& col : samples)
        {
            std::ranges::sort(col);
            std::cout << ' ' << col[7];
        }
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        Check(samples[0][7] > 0 && samples[1][7] == 0 && samples[2][7] == 0);
#endif
        std::cout << '\n';
    }
} // namespace

int main(int argc, char** argv)
{
    Check(argc == 4);
    Policy policy{
        {std::filesystem::absolute(argv[1]), std::filesystem::current_path(), argv[2], argv[3]}};
    Check(Digest(policy.Expected.Worker) == policy.Expected.WorkerDigest);
    Exercise(policy);
    Compare(policy);
    std::cout << "Wasm admission, revocation, child loss, checked grouping and cleanup passed\n";
}
