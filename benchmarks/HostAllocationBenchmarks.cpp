#include "../app/host/CompositionPlan.hpp"
#include "../app/host/CompositionRequest.hpp"
#include "../app/host/Configuration.hpp"
#include "../app/host/Foreground.hpp"
#include "../app/host/LocalControl.hpp"
#include "../app/host/Request.hpp"
#include "AllocationTracking.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>

template <typename Parse> int Probe(std::string_view name, Parse parse, auto matches)
{
    using namespace ue::benchmarks;

    SAllocationStats baseline;
    {
        AllocationScope scope(baseline);
        const auto result = parse();
        if (!result || !matches(*result))
        {
            return EXIT_FAILURE;
        }
    }

    if (baseline.Attempts == 0 || baseline.Allocations != baseline.Deallocations)
    {
        return EXIT_FAILURE;
    }

    for (std::uint64_t attempt = 1; attempt <= baseline.Attempts; ++attempt)
    {
        SAllocationStats stats;
        stats.FailOnAttempt = attempt;
        {
            AllocationScope scope(stats);
            const auto result = parse();
            if (result || result.error() != std::make_error_code(std::errc::not_enough_memory))
            {
                return EXIT_FAILURE;
            }
        }

        if (stats.InjectedFailures != 1 || stats.Allocations != stats.Deallocations)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << name << " allocation attempts: " << baseline.Attempts
              << "; requested bytes: " << baseline.RequestedBytes
              << "; all injection points verified\n";
    return EXIT_SUCCESS;
}

bool ForegroundAllocations()
{
    using namespace ue::benchmarks;
    using namespace ue::host;
    for (const int count : {1, 64, 1024})
    {
        SAllocationStats reference;
        {
            AllocationScope scope(reference);
            for (int index = 0; index < count; ++index)
            {
                Environment environment;
                if (!environment.Start() || !environment.CheckContributionCapacity(0) ||
                    !environment.Stop())
                    return false;
            }
        }
        SAllocationStats resident;
        {
            AllocationScope scope(resident);
            ForegroundHost owner;
            if (!owner.Start())
                return false;
            for (int index = 0; index < count; ++index)
                if (owner.Submit() != EForegroundWork::Completed)
                    return false;
            if (!owner.RequestDrain())
                return false;
        }
        if (reference.Allocations != reference.Deallocations ||
            resident.Allocations != resident.Deallocations)
            return false;
        std::cout << "Foreground checks " << count << ": reference attempts " << reference.Attempts
                  << ", resident attempts " << resident.Attempts << ", reference bytes "
                  << reference.RequestedBytes << ", resident bytes " << resident.RequestedBytes
                  << '\n';
    }
    return true;
}

bool ControlAllocations()
{
    using namespace ue::benchmarks;
    using namespace ue::host;
    ForegroundHost owner;
    if (!owner.Start())
        return false;
    for (const int count : {1, 64, 1024})
    {
        for (const bool gated : {false, true})
        {
            SAllocationStats stats;
            {
                AllocationScope scope(stats);
                ControlGate gate{owner, EControl::Status,
                                 std::chrono::steady_clock::time_point::max()};
                for (int i = 0; i < count; ++i)
                {
                    if (gated)
                    {
                        if (gate.Apply(EControl::Status, 0) != 4)
                            return false;
                    }
                    else
                    {
                        const auto value = owner.Snapshot();
                        if (value.State != EForegroundState::Ready || value.Active)
                            return false;
                    }
                }
            }
            if (stats.Attempts || stats.RequestedBytes)
                return false;
            std::cout << "Local status checks=" << count << " gated=" << gated
                      << " attempts=" << stats.Attempts << " bytes=" << stats.RequestedBytes
                      << '\n';
        }
    }
    return owner.RequestDrain();
}

int main()
{
    if (!ControlAllocations())
        return EXIT_FAILURE;
    if (!ForegroundAllocations())
        return EXIT_FAILURE;
    if (Probe(
            "Host JSON",
            []
            {
                return ue::host::ParseConfiguration(
                    R"({"schema":1,"limits":{"max_contributions":17}})");
            },
            [](const auto& config) { return config.MaxContributions() == 17; }) != EXIT_SUCCESS)
        return EXIT_FAILURE;
    if (Probe(
            "Invocation JSON",
            []
            {
                return ue::host::ParseRequest(
                    R"({"schema":1,"contribution":{"id":"demo.scalar","version":"1.0.0"},)"
                    R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
                    R"("inputs":{"input":{"type":"uint64","value":"18446744073709551615"}},"timeout_ms":60000})");
            },
            [](const auto& request) { return request.Input == UINT64_MAX; }) != EXIT_SUCCESS)
        return EXIT_FAILURE;
    if (Probe(
            "Composition run JSON",
            []
            {
                return ue::host::ParseCompositionRequest(
                    R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
                    R"("inputs":{"input":{"type":"uint64","value":"40"}},"timeout_ms":5000})");
            },
            [](const auto& request) { return request.Input == 40; }) != EXIT_SUCCESS)
        return EXIT_FAILURE;
    return Probe(
        "Composition plan JSON",
        []
        {
            return ue::host::ParseCompositionPlan(
                R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"run",)"
                R"("definitions":[{"name":"run","kind":"sequence","nodes":[)"
                R"({"name":"step","contribution":{"id":"demo.scalar","version":"1.0.0"},)"
                R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
                R"("inputs":{"input":{"input":"input"}}}],)"
                R"("outputs":{"output":{"node":"step","output":"output"}}}]})");
        },
        [](const auto& plan) { return plan.Definitions.size() == 1 && plan.Entry == "run"; });
}
