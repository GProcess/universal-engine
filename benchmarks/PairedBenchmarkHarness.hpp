#pragma once

#if defined(UE_CONTROL_ALLOCATION_BENCHMARK) || defined(UE_SEQUENCE_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#else
#include <algorithm>
#include <array>
#include <chrono>
#include <ratio>
#endif

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace ue::benchmarks::detail
{
    inline void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename Operation> void Measure(std::string_view name, Operation operation)
    {
        Require(operation(), "Warmup failed");
#if defined(UE_CONTROL_ALLOCATION_BENCHMARK) || defined(UE_SEQUENCE_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            Require(operation(), "Allocation workload failed");
        }

        Require(stats.Allocations == stats.Deallocations && stats.Allocations != 0,
                "Unexpected allocation balance");
        std::cout << name << " allocations=" << stats.Allocations
                  << " bytes=" << stats.RequestedBytes << " frees=" << stats.Deallocations << '\n';
#else
        using Clock = std::chrono::steady_clock;
        constexpr std::size_t Iterations = 128;
        std::array<double, 7> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();

            for (std::size_t i = 0; i < Iterations; ++i)
            {
                Require(operation(), "Timing workload failed");
            }

            sample = std::chrono::duration<double, std::micro>(Clock::now() - start).count() /
                     static_cast<double>(Iterations);
        }

        std::sort(samples.begin(), samples.end());
        std::cout << name << " median_us=" << samples[3] << '\n';
#endif
    }
} // namespace ue::benchmarks::detail
