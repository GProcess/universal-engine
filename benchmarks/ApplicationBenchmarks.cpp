#include "../app/host/BoundedRun.hpp"
#include "../examples/interop/Applications.hpp"

#if defined(UE_ALLOCATION_FAILURE_INJECTION)
#include "AllocationTracking.hpp"
#endif
#include <charconv>
#include <fstream>
#include <iostream>

namespace
{
    namespace io = ue::interop;
    namespace host = ue::host;
    using Value = host::SBoundedInput;

    void Check(bool success)
    {
        if (!success)
        {
            std::abort();
        }
    }

    void Encode(Value& value, io::SExpectedValue type, std::span<const std::byte> payload)
    {
        value.Size =
            io::EncodeValue({type.SemanticId, io::detail::RepresentationId(type.Representation),
                             type.SemanticVersion, type.RepresentationVersion, payload},
                            type, value.Bytes)
                .value();
    }

    // Direct reference for these exact generated LF workloads only.
    void Direct(std::size_t domain, const Value& initial, Value& output)
    {
        const auto data = io::InspectValue(initial.Frame(), sample::Bytes(domain)).value().Payload;
        Check(ue::boundary::IsUtf8(data));
        std::string_view text{reinterpret_cast<const char*>(data.data()), data.size()};
        std::array<io::SRecordView, 64> totals{};
        std::size_t used = 0;
        while (!text.empty())
        {
            const auto end = text.find('\n');
            Check(end != text.npos);
            const auto row = text.substr(0, end);
            text.remove_prefix(end + 1);
            const auto tab = row.find('\t');
            Check(tab != row.npos && tab && tab <= 32);
            const auto key = row.substr(0, tab);
            auto field = row.substr(tab + 1);
            std::uint64_t value = 1;
            if (domain == 0)
            {
                Check(field.ends_with("\tms"));
                field.remove_suffix(3);
                const auto parsed =
                    std::from_chars(field.data(), field.data() + field.size(), value);
                Check(parsed.ec == std::errc{} && parsed.ptr == field.data() + field.size());
            }
            else
            {
                Check((key == "WARN" || key == "ERROR") && !field.empty());
            }
            auto entries = std::span{totals}.first(used);
            auto match = std::ranges::find(entries, key, &io::SRecordView::Key);
            if (match == entries.end())
            {
                Check(used < totals.size());
                totals[used++] = {key, value};
            }
            else
            {
                Check(match->Value <= UINT64_MAX - value);
                match->Value += value;
            }
        }
        std::array<std::byte, io::MaximumBatchSize> body{};
        const auto size = io::EncodeRecords(std::span{totals}.first(used), body).value();
        Encode(output, sample::Group.Output, std::span{body}.first(size));
    }

    template <class Operation> std::uint64_t Measure(Operation operation)
    {
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        ue::benchmarks::SAllocationStats stats{};
        ue::benchmarks::AllocationScope tracking{stats};
        operation();
        return stats.Allocations;
#else
        const auto start = host::Clock::now();
        operation();
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(host::Clock::now() - start)
                .count());
#endif
    }

#if !defined(UE_ALLOCATION_FAILURE_INJECTION)
    std::uint64_t ControllerCost()
    {
#ifdef _WIN32
        ULONG64 cycles = 0;
        Check(QueryProcessCycleTime(GetCurrentProcess(), &cycles) != 0);
        return cycles;
#else
        timespec value{};
        Check(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &value) == 0);
        return static_cast<std::uint64_t>(value.tv_sec) * 1000000000 +
               static_cast<std::uint64_t>(value.tv_nsec);
#endif
    }
#endif

    // Fixed trusted comparison only. Keep the end-to-end RunBounded sample independent.
    using Costs = std::array<std::uint64_t, 9>;
    Costs Routes(const host::SBoundedProfile& profile, const host::SBoundedPlan& plan,
                 const host::SBoundedSelection& selection, Value& current, Value& scratch)
    {
        const auto steps = selection.Steps();
        const auto& policy = profile.Authority;
        Check(steps.size() == 4 && policy.Command(true, policy.Context) &&
              policy.Plan(plan, policy.Context));
        for (const auto& step : steps)
            Check(step.Adapter ? policy.Adapter(*step.Adapter, policy.Context)
                               : policy.Offer(*step.Member, *step.Offer, policy.Context));
        const auto& validator = *steps[0].Member->Native;
        const auto& parser = *steps[2].Member->External;
        const auto& guest = *steps[3].Member->Wasm;
        const ue::process::SInteractionControl control{
            {}, host::Clock::now() + std::chrono::seconds{15}};
        std::unique_ptr<io::NativeExchange> native;
        std::unique_ptr<io::ExternalExchange> external;
        std::unique_ptr<io::WasmExchange> wasm;
        Costs costs{};
        costs[0] = Measure(
            [&]
            {
                native = io::NativeExchange::Open(validator.Acquire(validator.Context).value(),
                                                  steps[0].Member->Offers, validator.Policy)
                             .value();
                auto process =
                    ue::process::PreparedProcess::Prepare(*parser.Specification, parser.Process)
                        .value();
                external = io::ExternalExchange::Open(std::move(process), parser.Origin,
                                                      steps[2].Member->Offers, parser.Process,
                                                      parser.Transfer, parser.Policy, control)
                               .value();
                wasm = io::WasmExchange::Open(*guest.Deployment, *steps[3].Offer, guest.Authority,
                                              guest.Process, guest.Transfer, control)
                           .value();
            });
        Check(native->Supports(*steps[0].Offer) && external->Supports(*steps[2].Offer) &&
              wasm->Supports(*steps[3].Offer));
        costs[1] = Measure(
            [&]
            {
                scratch.Size =
                    native
                        ->Invoke(*steps[0].Offer, current.Frame(), scratch.Bytes, validator.Policy)
                        .value();
            });
        Check(std::ranges::equal(current.Frame(), scratch.Frame()));
        const auto frame = io::InspectValue(scratch.Frame(), steps[1].Input()).value();
        costs[2] = Measure(
            [&]
            {
                current.Size = io::AdaptValue(frame, std::span{steps[1].Adapter, 1},
                                              steps[1].Adapter->Selection, current.Bytes,
                                              {false, true, true, true})
                                   .value();
            });
        Check(std::ranges::equal(
            frame.Payload, io::InspectValue(current.Frame(), steps[1].Output()).value().Payload));
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        // Selected byte spans only. Validate.cpp, EncodeFrame payload, two
        // EncodeRequest input copies and one ExternalExchange reply per child.
        costs[8] = scratch.Size + frame.Payload.size() + 2 * current.Size;
#endif
        // A separate transport codec control, outside both live round trips.
        std::array<std::byte, io::protocol::RequestCapacity> wire;
        const auto pack = [&](std::size_t column, const Value& value, std::uint32_t ordinal)
        {
            std::size_t size = 0;
            costs[column] = Measure(
                [&]
                { size = io::protocol::EncodeRequest(1, ordinal, value.Frame(), wire).value(); });
            Check(size > value.Size &&
                  std::ranges::equal(std::span{wire}.first(size).last(value.Size), value.Frame()));
        };
        pack(6, current, steps[2].Offer == &steps[2].Member->Offers.front() ? 0U : 1U);
        costs[3] = Measure(
            [&]
            {
                scratch.Size = external
                                   ->Invoke(*steps[2].Offer, current.Frame(), scratch.Bytes,
                                            parser.Policy, control)
                                   .value();
            });
        pack(7, scratch, 0);
        costs[4] = Measure(
            [&] { current.Size = wasm->Invoke(scratch.Frame(), current.Bytes, control).value(); });
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        costs[8] += 3 * scratch.Size + current.Size;
#endif
        costs[5] = Measure(
            [&]
            {
                Check(wasm->Close().has_value());
                wasm.reset();
                Check(external->Close().has_value());
                external.reset();
                native.reset();
                Check(validator.Release(validator.Context).has_value());
            });
        return costs;
    }

    void Compare(const host::SBoundedProfile& profile, std::size_t domain,
                 const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>{file}, {}};
        const auto plan = host::ParseBoundedPlan(bytes).value();
        std::string rows;
        for (std::size_t i = 0; i < 128; ++i)
        {
            if (domain == 0)
            {
                rows += std::to_string(i % 64) + "\t12\tms\n";
            }
            else
            {
                rows += i % 2 ? "WARN\tevent\n" : "ERROR\tevent\n";
            }
        }
        auto initial = std::make_unique<Value>();
        auto expected = std::make_unique<Value>();
        auto current = std::make_unique<Value>();
        auto scratch = std::make_unique<Value>();
        Encode(*initial, sample::Bytes(domain), std::as_bytes(std::span{rows}));
        Direct(domain, *initial, *expected);
        constexpr std::size_t samples = 15;
#if !defined(UE_ALLOCATION_FAILURE_INJECTION)
        std::array<std::array<std::uint64_t, samples>, 2> cpu{};
#endif
        std::array<std::array<std::uint64_t, samples>, 3> results{};
        std::array<std::array<std::uint64_t, samples>, Costs{}.size()> stages{};
        for (std::size_t i = 0; i <= samples; ++i)
        {
            host::SBoundedSelection selection;
            const auto setup =
                Measure([&] { selection = host::SelectBoundedPlan(profile, plan, 64).value(); });
            if (i)
            {
                results[0][i - 1] = setup;
            }
            const auto routes = [&]
            {
                *current = *initial;
                const auto costs = Routes(profile, plan, selection, *current, *scratch);
                Check(std::ranges::equal(current->Frame(), expected->Frame()));
                if (i)
                    for (std::size_t j = 0; j < costs.size(); ++j)
                        stages[j][i - 1] = costs[j];
            };
            if (i % 2)
                routes();
            for (const bool mixed : {i % 2 == 0, i % 2 != 0})
            {
                *current = *initial;
#if !defined(UE_ALLOCATION_FAILURE_INJECTION)
                const auto before = ControllerCost();
#endif
                const auto cost = Measure(
                    [&]
                    {
                        if (mixed)
                        {
                            const auto result =
                                host::RunBounded(profile, selection, &plan, *current,
                                                 {host::Clock::now() + std::chrono::seconds{15}});
                            Check(result.HasOutput && result.Completed == 4 &&
                                  result.Cleanup == host::ECleanup::Complete);
                        }
                        else
                        {
                            Direct(domain, *initial, *current);
                        }
                        Check(std::ranges::equal(current->Frame(), expected->Frame()));
                    });
                if (i)
                {
#if !defined(UE_ALLOCATION_FAILURE_INJECTION)
                    cpu[mixed ? 1 : 0][i - 1] = ControllerCost() - before;
#endif
                    results[mixed ? 2 : 1][i - 1] = cost;
                }
            }
            if (!(i % 2))
                routes();
        }
        std::cout << sample::Domains[domain] << " 128 rows, 15 pairs, median "
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
                  << "host C++ allocations"
#else
                  << "ns"
#endif
                  << " selection, direct, mixed:";
        for (auto& column : results)
        {
            std::ranges::sort(column);
            std::cout << ' ' << column[samples / 2];
        }
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        Check(results[0][7] == 0 && results[1][7] == 0 && results[2][7] > 0);
#endif
        std::cout << " | open native adapter parser-IPC guest-IPC close parser-pack guest-pack";
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
        Check(
            stages.back().front() > 0 &&
            std::ranges::all_of(stages.back(), [&](auto n) { return n == stages.back().front(); }));
        std::cout << " selected-copy-bytes";
#endif
        for (std::size_t j = 0; j < stages.size(); ++j)
        {
            auto& stage = stages[j];
            std::ranges::sort(stage);
            if (j + 1 != stages.size() || stage.front())
                std::cout << ' ' << stage[samples / 2];
        }
#if !defined(UE_ALLOCATION_FAILURE_INJECTION)
#ifdef _WIN32
        std::cout << " | direct mixed controller cycles";
#else
        std::cout << " | direct mixed controller CPU ns";
#endif
        for (auto& column : cpu)
        {
            std::ranges::sort(column);
            std::cout << ' ' << column[samples / 2];
        }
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
    Check(argc == 3);
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    Check(Measure([] { ::operator delete(::operator new(32)); }) > 0);
#endif
    const sample::Deployment deployment;
    const auto profile = deployment.Profile();
    Compare(profile, 0, argv[1]);
    Compare(profile, 1, argv[2]);
    return EXIT_SUCCESS;
}
