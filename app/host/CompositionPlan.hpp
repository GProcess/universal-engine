#pragma once

#include "CompositionRequest.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace ue::host
{
    inline constexpr std::size_t MaximumPlanBytes = 64 * 1024;
    inline constexpr std::size_t MaximumPlanDepth = 12;
    inline constexpr std::size_t MaximumPlanEvents = 4096;
    inline constexpr std::size_t MaximumDefinitions = 32;
    inline constexpr std::size_t MaximumPlanNodes = 128;
    inline constexpr std::size_t MaximumPlanConnections = 256;
    inline constexpr std::size_t MaximumPlanPorts = 512;
    inline constexpr std::size_t MaximumPlanProperties = 512;
    inline constexpr std::size_t MaximumPlanIdentifierBytes = 64 * 1024;
    inline constexpr std::size_t MaximumLocalNameBytes = 63;
    inline constexpr std::size_t MaximumExpansionDepth = 16;
    inline constexpr std::size_t MaximumActivations = 1024;
    inline constexpr std::size_t MaximumLeafInvocations = 512;
    inline constexpr std::size_t MaximumIterations = 64;

    enum class EPlanKind
    {
        Sequence,
        Graph,
        Conditional,
        Repetition
    };

    enum class EComparison
    {
        Equal,
        LessThan
    };

    struct SPlanOffer
    {
        information::ContributionId Contribution;
        SVersion ContributionVersion;
        information::ContractId Contract;
        SVersion ContractVersion;
    };

    struct SPlanSource
    {
        // Empty means the outer input; otherwise a previous node's output.
        std::string Node;
    };

    struct SPlanNode
    {
        std::string Name;
        SPlanSource Input;
        std::optional<SPlanOffer> Offer;
        std::string Definition;
    };

    struct SPlanPredicate
    {
        EComparison Comparison = EComparison::Equal;
        std::uint64_t Constant = 0;
    };

    struct SPlanDefinition
    {
        std::string Name;
        EPlanKind Kind = EPlanKind::Sequence;
        std::vector<SPlanNode> Nodes;
        SPlanSource Output;
        SPlanPredicate Predicate;
        std::string First;
        std::string Second;
        std::size_t MaxIterations = 0;
    };

    // Owned, private structural description. No live associations or grants.
    struct SCompositionPlan
    {
        PlanId Id;
        SVersion Version;
        std::string Entry;
        std::vector<SPlanDefinition> Definitions;
    };

    // Checks document and local structure only. Deployment association,
    // M07 contract/property budgets and runtime admission are separate.
    [[nodiscard]] TResult<SCompositionPlan> ParseCompositionPlan(std::string_view bytes) noexcept;
} // namespace ue::host
