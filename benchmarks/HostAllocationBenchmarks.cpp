#include "../app/host/Configuration.hpp"
#include "AllocationTracking.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>

int main()
{
    using namespace ue::benchmarks;
    constexpr std::string_view input = R"({"schema":1,"limits":{"max_contributions":17}})";
    SAllocationStats baseline;
    {
        AllocationScope scope(baseline);
        const auto result = ue::host::ParseConfiguration(input);
        if (!result || result->MaxContributions() != 17)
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
            const auto result = ue::host::ParseConfiguration(input);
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

    std::cout << "Host JSON allocation attempts: " << baseline.Attempts
              << "; requested bytes: " << baseline.RequestedBytes
              << "; all injection points verified\n";
    return EXIT_SUCCESS;
}
