#pragma once

#include "CompositionPlan.hpp"
#include "Discovery.hpp"

namespace ue::host
{
    // Borrowed, exact declared associations. The selected profile and its
    // definitions must remain stable; this result grants no execution rights.
    struct SSelectedOffer
    {
        const SModule* Module;
        const SOffer* Offer;
        const SExternalSource* External = nullptr;
    };

    [[nodiscard]] std::expected<SSelectedOffer, ECode>
    SelectOffer(const SProfile& profile, const information::ContributionId& contribution,
                SVersion contributionVersion, const information::ContractId& contract,
                SVersion contractVersion) noexcept;

    [[nodiscard]] TResult<void>
    CheckSelectedBinding(const SSelectedOffer& selected,
                         const contributions::ContributionBinding& binding) noexcept;

    struct SSelectedLeaf
    {
        std::size_t Definition;
        std::size_t Node;
        SSelectedOffer Selected;
    };

    struct SPlanSelection
    {
        const information::NativeRepresentation* Representation = nullptr;
        std::vector<SSelectedLeaf> Leaves;
    };

    // Passive declaration resolution only. All branches and declared leaves
    // are inspected; no activation, trust or operator callback is performed.
    [[nodiscard]] std::expected<SPlanSelection, ECode>
    SelectCompositionPlan(const SProfile& profile, const SCompositionPlan& plan,
                          std::size_t maxContributions,
                          const SDeadline* deadline = nullptr) noexcept;
} // namespace ue::host
