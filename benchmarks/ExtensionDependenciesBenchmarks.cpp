#include <ue/extension/Dependencies.hpp>

#if defined(UE_EXTENSION_DEPENDENCIES_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new>
#else
#include <chrono>
#include <ratio>
#endif

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace ue::benchmarks
{
    bool ReferenceDependencyChain(std::span<const extension::TrustAssessment>) noexcept;
}

namespace
{
    using namespace ue;
    using namespace ue::extension;
    constexpr std::string_view Digest =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    constexpr std::array Abi{abi::AbiV1};

    ETrustDecision Approve(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept
    {
        return ETrustDecision::Approved;
    }

    std::vector<TrustAssessment> Chain(std::size_t size)
    {
        std::vector<TrustAssessment> nodes;
        nodes.reserve(size);
        for (std::size_t i = 0; i < size; ++i)
        {
            const auto name = "demo.node_" + std::to_string(1000 + i);
            const auto target = "demo.node_" + std::to_string(1001 + i);
            const std::array deps{SDependencyDeclaration{
                target, EDependencyKind::Required, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
            auto candidate = ExtensionMetadata::Create(
                2, name, {1, 0, 0}, Abi, Digest,
                i + 1 == size ? std::span<const SDependencyDeclaration>{}
                              : std::span<const SDependencyDeclaration>{deps});
            if (!candidate)
                std::abort();
            auto observation = candidate->Clone();
            if (!observation)
                std::abort();
            nodes.push_back(TrustAssessment::Evaluate(
                std::move(*candidate), {&*observation, Digest}, {&Approve, nullptr}));
        }
        return nodes;
    }

    bool Engine(std::span<const TrustAssessment> nodes) noexcept
    {
        auto plan = DependencyPlan::Resolve(nodes);
        if (!plan || plan->Candidates().size() != nodes.size() ||
            plan->Order().size() != nodes.size() || plan->Relations().size() + 1 != nodes.size() ||
            !plan->Omitted().empty())
            return false;
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            if (plan->Order()[i] != nodes.size() - i - 1 ||
                !plan->Candidates()[i].Matches(nodes[i].Candidate()))
                return false;
            if (i + 1 < nodes.size() &&
                plan->Relations()[i] != SResolvedDependency{i, i + 1, EDependencyKind::Required})
                return false;
        }
        return true;
    }

    using Operation = bool (*)(std::span<const TrustAssessment>) noexcept;

    bool Measure(std::string_view name, Operation operation, std::span<const TrustAssessment> nodes)
    {
        constexpr std::size_t iterations = 256;
        const auto batch = [&]()
        {
            for (std::size_t i = 0; i < iterations; ++i)
                if (!operation(nodes))
                    return false;
            return true;
        };
        if (!batch())
            return false;
        std::cout << name << ": " << nodes.size() << " nodes, " << iterations << " plans\n";
#if defined(UE_EXTENSION_DEPENDENCIES_ALLOCATION_BENCHMARK)
        benchmarks::SAllocationStats stats{};
        bool ok;
        {
            const benchmarks::AllocationScope scope{stats};
            ok = batch();
        }
        std::cout << "  C++ allocations: " << stats.Allocations
                  << ", bytes: " << stats.RequestedBytes
                  << ", deallocations: " << stats.Deallocations << '\n';
        return ok && stats.Allocations == stats.Deallocations &&
               stats.Allocations <= iterations * (4 + 3 * nodes.size());
#else
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            const auto start = std::chrono::steady_clock::now();
            if (!batch())
                return false;
            const auto end = std::chrono::steady_clock::now();
            sample = std::chrono::duration<double, std::nano>(end - start).count() /
                     static_cast<double>(iterations);
            if (sample <= 0.0)
                return false;
        }
        std::ranges::sort(samples);
        std::cout << "  Minimum/median/maximum (ns/plan): " << samples.front() << '/'
                  << samples[samples.size() / 2] << '/' << samples.back() << '\n';
        return true;
#endif
    }

#if defined(UE_EXTENSION_DEPENDENCIES_ALLOCATION_BENCHMARK)
    bool FailureChecks(std::span<const TrustAssessment> nodes)
    {
        benchmarks::SAllocationStats control{};
        {
            const benchmarks::AllocationScope scope{control};
            void* p = ::operator new(32);
            ::operator delete(p);
        }
        if (control.Allocations != 1 || control.Deallocations != 1 || control.RequestedBytes != 32)
            return false;
        benchmarks::SAllocationStats baseline{};
        {
            const benchmarks::AllocationScope scope{baseline};
            if (!Engine(nodes))
                return false;
        }
        if (baseline.Attempts == 0 || baseline.Allocations != baseline.Deallocations)
            return false;
        for (std::uint64_t failure = 1; failure <= baseline.Attempts; ++failure)
        {
            benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = failure;
            {
                const benchmarks::AllocationScope scope{stats};
                auto plan = DependencyPlan::Resolve(nodes);
                if (plan || plan.error().Reason != EDependencyError::ResourceExhausted)
                    return false;
            }
            if (stats.Attempts != failure || stats.Allocations != stats.Deallocations)
                return false;
        }
        std::cout << "Dependency plan allocation failures: " << baseline.Attempts << '/'
                  << baseline.Attempts << " OK\n";
        return true;
    }
#endif
} // namespace

int main()
{
    for (const std::size_t size : {8U, 32U, 128U})
    {
        const auto nodes = Chain(size);
        if (!Measure("Reference chain", &ue::benchmarks::ReferenceDependencyChain, nodes) ||
            !Measure("Resolved chain", &Engine, nodes))
            return EXIT_FAILURE;
#if defined(UE_EXTENSION_DEPENDENCIES_ALLOCATION_BENCHMARK)
        if (size == 8 && !FailureChecks(nodes))
            return EXIT_FAILURE;
#endif
    }
    std::cout << "Extension dependencies benchmarks: OK\n";
    return EXIT_SUCCESS;
}
