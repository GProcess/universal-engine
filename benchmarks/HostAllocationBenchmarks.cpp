#include "../app/host/Configuration.hpp"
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

int main()
{
    if (Probe(
            "Host JSON",
            []
            {
                return ue::host::ParseConfiguration(
                    R"({"schema":1,"limits":{"max_contributions":17}})");
            },
            [](const auto& config) { return config.MaxContributions() == 17; }) != EXIT_SUCCESS)
        return EXIT_FAILURE;
    return Probe(
        "Invocation JSON",
        []
        {
            return ue::host::ParseRequest(
                R"({"schema":1,"contribution":{"id":"demo.scalar","version":"1.0.0"},)"
                R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
                R"("inputs":{"input":{"type":"uint64","value":"18446744073709551615"}},"timeout_ms":60000})");
        },
        [](const auto& request) { return request.Input == UINT64_MAX; });
}
