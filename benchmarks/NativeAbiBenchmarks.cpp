#include <ue/abi/Extension.h>

#if defined(UE_NATIVE_ABI_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#else
#include <algorithm>
#include <array>
#include <chrono>
#include <ratio>
#endif

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string_view>

extern "C" ue_abi_status UE_ABI_CALL
ue_benchmark_reference_query(uint32_t major, uint32_t minor, uint32_t capacity,
                             ue_abi_extension_descriptor* output) noexcept;

namespace
{
#if defined(UE_NATIVE_ABI_ALLOCATION_BENCHMARK)
    constexpr std::size_t Iterations = 1000;

    bool ValidateInstrumentation()
    {
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }
        return stats.Allocations == 1 && stats.RequestedBytes == 32 && stats.Deallocations == 1;
    }
#else
    constexpr std::size_t Iterations = 262144;
#endif

    bool RunBatch(ue_abi_extension_query_fn query, std::uint32_t capacity,
                  ue_abi_status expected) noexcept
    {
        for (std::size_t i = 0; i < Iterations; ++i)
        {
            ue_abi_extension_descriptor output{71, 72, 73};
            if (query(UE_ABI_MAJOR, UE_ABI_MINOR, capacity, &output) != expected)
            {
                return false;
            }
            if (expected == UE_ABI_OK)
            {
                if (output.struct_size != UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE ||
                    output.abi_major != UE_ABI_MAJOR || output.abi_minor != UE_ABI_MINOR)
                {
                    return false;
                }
            }
            else if (output.struct_size != 71 || output.abi_major != 72 || output.abi_minor != 73)
            {
                return false;
            }
        }
        return true;
    }

    bool Measure(std::string_view name, ue_abi_extension_query_fn query, std::uint32_t capacity,
                 ue_abi_status expected)
    {
        if (!RunBatch(query, capacity, expected))
        {
            return false;
        }
        std::cout << name << ": " << Iterations << " calls\n";
#if defined(UE_NATIVE_ABI_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        bool valid = false;
        {
            const ue::benchmarks::AllocationScope scope{stats};
            valid = RunBatch(query, capacity, expected);
        }
        std::cout << "  C++ allocations: " << stats.Allocations
                  << ", bytes: " << stats.RequestedBytes
                  << ", deallocations: " << stats.Deallocations << '\n';
        return valid && stats.Allocations == 0 && stats.RequestedBytes == 0 &&
               stats.Deallocations == 0;
#else
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            const auto start = std::chrono::steady_clock::now();
            const auto valid = RunBatch(query, capacity, expected);
            const auto end = std::chrono::steady_clock::now();
            if (!valid)
            {
                return false;
            }
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            if (elapsed.count() <= 0.0)
            {
                return false;
            }
            sample = elapsed.count() / static_cast<double>(Iterations);
        }
        std::cout << "  Samples (ns/call):";
        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }
        std::cout << '\n';
        std::sort(samples.begin(), samples.end());
        std::cout << "  Minimum/median/maximum (ns/call): " << samples.front() << '/'
                  << samples[samples.size() / 2] << '/' << samples.back() << '\n';
        return true;
#endif
    }
} // namespace

int main()
{
#if defined(UE_NATIVE_ABI_ALLOCATION_BENCHMARK)
    if (!ValidateInstrumentation())
    {
        return EXIT_FAILURE;
    }
    std::cout << "Allocation instrumentation: OK\n";
#endif
    if (!Measure("Reference success", &ue_benchmark_reference_query,
                 UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE, UE_ABI_OK) ||
        !Measure("C ABI success", &ue_extension_query, UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                 UE_ABI_OK) ||
        !Measure("Reference refusal", &ue_benchmark_reference_query, 0,
                 UE_ABI_INSUFFICIENT_CAPACITY) ||
        !Measure("C ABI refusal", &ue_extension_query, 0, UE_ABI_INSUFFICIENT_CAPACITY))
    {
        std::cerr << "Native ABI benchmark failure\n";
        return EXIT_FAILURE;
    }
    std::cout << "Native ABI benchmarks: OK\n";
    return EXIT_SUCCESS;
}
