#include <ue/extension/Trust.hpp>

#if defined(UE_EXTENSION_DISCOVERY_ALLOCATION_BENCHMARK)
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
    bool ReferenceDiscovery(std::string_view, const extension::SHostEvidence&,
                            extension::STrustPolicy, extension::ETrustDecision,
                            extension::ETrustReason) noexcept;
    extension::ETrustDecision ApproveDiscovery(const extension::ExtensionMetadata&,
                                                 const extension::SHostEvidence&, void*) noexcept;
} // namespace ue::benchmarks

namespace
{
    using namespace ue::extension;
    constexpr std::string_view Declaration =
        "schema=1\nid=demo.native_extension_benchmark\nversion=3.2.1\nabi=1.0,2.1\n"
        "sha256=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\n";
    constexpr std::string_view Digest =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    constexpr std::string_view WrongDigest =
        "1123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    using Operation = bool (*)(std::string_view, const SHostEvidence&, STrustPolicy,
                               ETrustDecision, ETrustReason) noexcept;

#if defined(UE_EXTENSION_DISCOVERY_ALLOCATION_BENCHMARK)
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
    constexpr std::size_t Iterations = 32768;
#endif

    bool EngineDiscovery(std::string_view declaration, const SHostEvidence& evidence,
                         STrustPolicy policy, ETrustDecision expected, ETrustReason reason) noexcept
    {
        auto candidate = DiscoverExtension(declaration);
        if (!candidate)
        {
            return false;
        }
        const auto result = TrustAssessment::Evaluate(std::move(*candidate), evidence, policy);
        return result.Candidate().HasValue() &&
               result.Candidate().Id().Text() == "demo.native_extension_benchmark" &&
               result.Decision() == expected && result.Reason() == reason;
    }

    bool RunBatch(Operation operation, const SHostEvidence& evidence, ETrustDecision decision,
                  ETrustReason reason) noexcept
    {
        const STrustPolicy policy{&ue::benchmarks::ApproveDiscovery, nullptr};
        for (std::size_t i = 0; i < Iterations; ++i)
        {
            if (!operation(Declaration, evidence, policy, decision, reason))
            {
                return false;
            }
        }
        return true;
    }

    bool Measure(std::string_view name, Operation operation, const SHostEvidence& evidence,
                 ETrustDecision decision, ETrustReason reason)
    {
        if (!RunBatch(operation, evidence, decision, reason))
        {
            return false;
        }
        std::cout << name << ": " << Iterations << " discoveries\n";
#if defined(UE_EXTENSION_DISCOVERY_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        bool valid;
        {
            const ue::benchmarks::AllocationScope scope{stats};
            valid = RunBatch(operation, evidence, decision, reason);
        }
        std::cout << "  C++ allocations: " << stats.Allocations
                  << ", bytes: " << stats.RequestedBytes
                  << ", deallocations: " << stats.Deallocations << '\n';
        // At most one allocation for the owned identifier per discovery.
        return valid && stats.Allocations <= Iterations && stats.Allocations == stats.Deallocations;
#else
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            const auto start = std::chrono::steady_clock::now();
            const auto valid = RunBatch(operation, evidence, decision, reason);
            const auto end = std::chrono::steady_clock::now();
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            if (!valid || elapsed.count() <= 0.0)
            {
                return false;
            }
            sample = elapsed.count() / static_cast<double>(Iterations);
        }
        std::cout << "  Samples (ns/discovery):";
        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }
        std::cout << '\n';
        std::sort(samples.begin(), samples.end());
        std::cout << "  Minimum/median/maximum (ns/discovery): " << samples.front() << '/'
                  << samples[samples.size() / 2] << '/' << samples.back() << '\n';
        return true;
#endif
    }
} // namespace

int main()
{
    using namespace ue::benchmarks;
    using enum ETrustDecision;
    using enum ETrustReason;
#if defined(UE_EXTENSION_DISCOVERY_ALLOCATION_BENCHMARK)
    if (!ValidateInstrumentation())
    {
        return EXIT_FAILURE;
    }
    std::cout << "Allocation instrumentation: OK\n";
#endif
    const auto observed = DiscoverExtension(Declaration);
    if (!observed)
    {
        return EXIT_FAILURE;
    }
    const SHostEvidence evidence{&*observed, Digest};
    const SHostEvidence wrong{&*observed, WrongDigest};
    if (!Measure("Reference approval", &ReferenceDiscovery, evidence, Approved, PolicyDecision) ||
        !Measure("Discovery approval", &EngineDiscovery, evidence, Approved, PolicyDecision) ||
        !Measure("Reference mismatch", &ReferenceDiscovery, wrong, Denied, ArtifactMismatch) ||
        !Measure("Discovery mismatch", &EngineDiscovery, wrong, Denied, ArtifactMismatch) ||
        !Measure("Reference missing evidence", &ReferenceDiscovery, {}, Undetermined,
                 MissingEvidence) ||
        !Measure("Discovery missing evidence", &EngineDiscovery, {}, Undetermined,
                 MissingEvidence))
    {
        return EXIT_FAILURE;
    }
    std::cout << "Extension discovery benchmarks: OK\n";
    return EXIT_SUCCESS;
}
