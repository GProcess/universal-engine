#include "ControlBenchmarkOperations.hpp"
#include "PairedBenchmarkHarness.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
    using ue::benchmarks::detail::Measure;
    using ue::benchmarks::detail::Require;
} // namespace

int main()
{
    try
    {
#if defined(UE_CONTROL_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope scope{control};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }

        Require(control.Allocations == 1 && control.RequestedBytes == 32 &&
                    control.Deallocations == 1,
                "Allocation instrumentation validation failed");
#endif

        const ue::examples::control::SFixture fixture;
        Measure("Direct checked repetition",
                [&] { return ue::benchmarks::control::Direct(fixture); });
        Measure("Composed repetition", [&] { return ue::benchmarks::control::Composed(fixture); });
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
