#include "IsolationWorkload.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>

#if defined(UE_ISOLATION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue::benchmarks::isolation_workload;

    constexpr std::size_t Iterations = 16384;
    constexpr std::size_t Samples = 7;

    void Check(bool condition)
    {
        if (!condition)
        {
            std::cerr << "Isolation admission benchmark failed\n";
            std::abort();
        }
    }

    using Operation = bool (*)(std::uint64_t) noexcept;

    void Batch(Operation operation)
    {
        for (std::size_t index = 0; index < Iterations; ++index)
        {
            Check(operation(index + 1));
        }
    }

    double Measure(Operation operation)
    {
#if defined(UE_ISOLATION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            Batch(operation);
        }
        Check(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0);
        return 0;
#else
        const auto start = std::chrono::steady_clock::now();
        Batch(operation);
        const auto end = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::micro>(end - start).count();
#endif
    }

    void Report(const char* label, std::array<double, Samples> values)
    {
        std::cout << label << ": " << Samples << " samples x " << Iterations << " operations";
#if defined(UE_ISOLATION_ALLOCATION_BENCHMARK)
        (void)values;
        std::cout << ", C++ allocations 0, bytes 0, releases 0\n";
#else
        std::ranges::sort(values);
        std::cout << ", min/median/max (us): " << values.front() << '/' << values[Samples / 2]
                  << '/' << values.back() << '\n';
#endif
    }
} // namespace

int main()
{
#if defined(UE_ISOLATION_ALLOCATION_BENCHMARK)
    ue::benchmarks::SAllocationStats control{};
    {
        const ue::benchmarks::AllocationScope tracking{control};
        void* allocation = ::operator new(1);
        ::operator delete(allocation);
    }
    Check(control.Allocations == 1 && control.Deallocations == 1);
#endif
    std::array<double, Samples> reference{};
    std::array<double, Samples> engine{};
    for (std::size_t index = 0; index < Samples; ++index)
    {
        if (index % 2 == 0)
        {
            reference[index] = Measure(&ReferenceAdmission);
            engine[index] = Measure(&EngineAdmission);
        }
        else
        {
            engine[index] = Measure(&EngineAdmission);
            reference[index] = Measure(&ReferenceAdmission);
        }
    }
    Report("Reference simulated admission", reference);
    Report("Universal Engine simulated admission", engine);
}
