#pragma once

#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/information/Identity.hpp>

#include <cstddef>
#include <span>

namespace ue::benchmarks
{
    enum class EResolutionCase
    {
        CompareExact,
        CompareIndependent,
        ReferenceBinding,
        CreateBinding,
        CheckBinding,
        AssessMandatory,
        ExplicitHit,
        ExplicitMiss,
        AutomaticUnique,
        AutomaticAmbiguous,
        AutomaticPreferred,
        AutomaticRejected,
        AutomaticNoMatch
    };

    struct SResolutionBenchmarkContext
    {
        std::span<const contributions::SContributionRegistration> Available;
        std::span<const contributions::SContributionRegistration> Unavailable;
        contributions::SResolutionRequirements Requirements;
        contract::ContractView Independent;
        const contributions::ContributionBinding& Binding;
        contributions::SContributionRegistration Mandatory;
        contributions::SResolutionRequirements MandatoryRequirements;
        const information::ContributionId& Missing;
    };

    [[nodiscard]] bool RunResolutionCase(EResolutionCase operation,
                                         const SResolutionBenchmarkContext& context,
                                         std::size_t iteration);
} // namespace ue::benchmarks
