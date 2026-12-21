#include <ue/abi/Compatibility.hpp>

#if defined(UE_ABI_NEGOTIATION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#else
#include <algorithm>
#include <chrono>
#include <ratio>
#endif

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace ue::benchmarks
{
    abi::AbiNegotiationResult ReferenceNegotiate(ue_abi_extension_query_fn,
                                                 std::span<const abi::SAbiVersion>) noexcept;
    ue_abi_status UE_ABI_CALL RefuseAbi(std::uint32_t, std::uint32_t, std::uint32_t,
                                        ue_abi_extension_descriptor*) noexcept;
    ue_abi_status UE_ABI_CALL MalformAbi(std::uint32_t, std::uint32_t, std::uint32_t,
                                         ue_abi_extension_descriptor*) noexcept;
} // namespace ue::benchmarks

namespace
{
    using namespace ue::abi;
    using Operation = AbiNegotiationResult (*)(ue_abi_extension_query_fn,
                                               std::span<const SAbiVersion>) noexcept;
    constexpr std::array Preferences{SAbiVersion{2, 0}, AbiV1, AbiV1};

#if defined(UE_ABI_NEGOTIATION_ALLOCATION_BENCHMARK)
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

    bool RunBatch(Operation operation, ue_abi_extension_query_fn query,
                  std::optional<EAbiFailureReason> reason) noexcept
    {
        for (std::size_t i = 0; i < Iterations; ++i)
        {
            const auto result = operation(query, Preferences);
            if (!reason)
            {
                if (!result || result->Attempts != 1 || result->Descriptor.struct_size != 12 ||
                    result->Descriptor.abi_major != 1 || result->Descriptor.abi_minor != 0)
                {
                    return false;
                }
            }
            else
            {
                const bool refusal = *reason == EAbiFailureReason::IncompatibleVersion;
                if (result || result.error().Attempts != 1 || result.error().Reason != *reason ||
                    result.error().Requested != AbiV1 ||
                    result.error().Phase !=
                        (refusal ? EAbiFailurePhase::Query : EAbiFailurePhase::Validation) ||
                    result.error().Status != (refusal ? UE_ABI_INCOMPATIBLE_VERSION : UE_ABI_OK))
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool Measure(std::string_view name, Operation operation, ue_abi_extension_query_fn query,
                 std::optional<EAbiFailureReason> reason)
    {
        if (!RunBatch(operation, query, reason))
        {
            return false;
        }
        std::cout << name << ": " << Iterations << " calls\n";
#if defined(UE_ABI_NEGOTIATION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        bool valid;
        {
            const ue::benchmarks::AllocationScope scope{stats};
            valid = RunBatch(operation, query, reason);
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
            const auto valid = RunBatch(operation, query, reason);
            const auto end = std::chrono::steady_clock::now();
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            if (!valid || elapsed.count() <= 0.0)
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
    using namespace ue::benchmarks;
    using enum EAbiFailureReason;
#if defined(UE_ABI_NEGOTIATION_ALLOCATION_BENCHMARK)
    if (!ValidateInstrumentation())
    {
        return EXIT_FAILURE;
    }
    std::cout << "Allocation instrumentation: OK\n";
#endif
    if (!Measure("Reference success", &ReferenceNegotiate, &ue_extension_query, {}) ||
        !Measure("Negotiation success", &NegotiateAbi, &ue_extension_query, {}) ||
        !Measure("Reference refusal", &ReferenceNegotiate, &RefuseAbi, IncompatibleVersion) ||
        !Measure("Negotiation refusal", &NegotiateAbi, &RefuseAbi, IncompatibleVersion) ||
        !Measure("Reference malformed", &ReferenceNegotiate, &MalformAbi, InvalidSize) ||
        !Measure("Negotiation malformed", &NegotiateAbi, &MalformAbi, InvalidSize))
    {
        return EXIT_FAILURE;
    }
    std::cout << "ABI negotiation benchmarks: OK\n";
    return EXIT_SUCCESS;
}
