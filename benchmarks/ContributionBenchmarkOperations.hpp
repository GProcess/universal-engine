#pragma once

#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Identity.hpp>

#include <cstddef>

namespace ue::benchmarks
{
    enum class EContributionCase
    {
        FindHit,
        FindMiss,
        DiscoverNone,
        DiscoverOne,
        DiscoverAll,
        Duplicate,
        Availability,
        RemoveAndRegister,
        ColdRegister
    };

    [[nodiscard]] bool RegisterColdContribution(contributions::ContributionCatalog& catalog,
                                                contributions::ContributionView candidate);

    [[nodiscard]] bool RunContributionCase(EContributionCase operation,
                                           contributions::ContributionCatalog& catalog,
                                           contributions::ContributionView candidate,
                                           const information::ContributionId& missing,
                                           std::size_t count, std::size_t iteration);
} // namespace ue::benchmarks
