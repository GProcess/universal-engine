#include "SequenceBenchmarkOperations.hpp"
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
#if defined(UE_SEQUENCE_ALLOCATION_BENCHMARK)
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

        const ue::examples::sequence::SArithmeticFixture fixture;
        Measure("Direct checked sequence",
                [&] { return ue::benchmarks::sequence::Direct(fixture); });
        Measure("Composed sequence", [&] { return ue::benchmarks::sequence::Composed(fixture); });
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
