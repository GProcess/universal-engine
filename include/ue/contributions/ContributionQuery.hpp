#pragma once

#include <ue/Version.hpp>
#include <ue/information/Identity.hpp>

#include <functional>
#include <optional>

namespace ue::contributions
{
    enum class EContributionAvailability
    {
        Unknown,
        Unavailable,
        Available
    };

    // All supplied criteria must match. Referenced identities must remain valid
    // and stable throughout discovery.
    struct SContributionQuery
    {
        std::optional<std::reference_wrapper<const information::ContributionId>> Id = std::nullopt;
        std::optional<SVersion> Version = std::nullopt;
        std::optional<std::reference_wrapper<const information::ContributionKindId>> Kind =
            std::nullopt;
        std::optional<std::reference_wrapper<const information::ContractId>> ContractIdentity =
            std::nullopt;
        std::optional<SVersion> ContractVersion = std::nullopt;
        std::optional<EContributionAvailability> Availability = std::nullopt;
    };
} // namespace ue::contributions
