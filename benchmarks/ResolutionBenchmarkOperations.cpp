#include "ResolutionBenchmarkOperations.hpp"

#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contributions/ContributionQuery.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>

#include <compare>
#include <expected>
#include <functional>
#include <system_error>
#include <utility>

namespace
{
    using ue::contributions::ContributionView;
    using ue::contributions::SContributionRegistration;
    using ue::information::ECompatibility;

    ue::TResult<std::weak_ordering> PreferHigherMajor(const SContributionRegistration& first,
                                                      const SContributionRegistration& second)
    {
        return std::weak_ordering{first.Contribution.Descriptor().Version().Major <=>
                                  second.Contribution.Descriptor().Version().Major};
    }

    // Equivalent successful structural association, with one full comparison.
    // Benchmark reference only, not a second public binding implementation.
    ue::TResult<std::pair<ue::contract::ContractView, ContributionView>>
    MakeReferenceBinding(ue::contract::ContractView requested,
                         ContributionView contribution) noexcept
    {
        if (const auto checked = contribution.CheckAssociations(); !checked)
        {
            return std::unexpected(checked.error());
        }

        const auto offered = contribution.Contract();

        if (!offered)
        {
            const auto checked = ue::contract::CompareContracts(requested, requested);

            if (!checked)
            {
                return std::unexpected(checked.error());
            }

            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        const auto comparison = ue::contract::CompareContracts(requested, *offered);

        if (!comparison)
        {
            return std::unexpected(comparison.error());
        }

        if (comparison->DirectCompatibility != ECompatibility::Compatible)
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        return std::pair{requested, contribution};
    }
} // namespace

namespace ue::benchmarks
{
    bool RunResolutionCase(EResolutionCase operation, const SResolutionBenchmarkContext& context,
                           std::size_t iteration)
    {
        using contributions::ContributionBinding;
        using contributions::EResolutionEligibility;
        using contributions::ResolveAutomatic;
        using contributions::ResolveExplicit;

        const auto& candidate = context.Available[iteration % context.Available.size()];
        const auto& descriptor = candidate.Contribution.Descriptor();
        const auto requested = context.Requirements.Contract;

        switch (operation)
        {
        case EResolutionCase::CompareExact:
        {
            const auto result = contract::CompareContracts(requested, requested);

            return result && result->HasMatchingAssociations() &&
                   result->DirectCompatibility == ECompatibility::Compatible;
        }

        case EResolutionCase::CompareIndependent:
        {
            const auto result = contract::CompareContracts(requested, context.Independent);

            return result && result->HasMatchingMetadata() && !result->SameSignature &&
                   result->InputCompatibility == ECompatibility::Compatible &&
                   result->OutputCompatibility == ECompatibility::Compatible &&
                   result->DirectCompatibility == ECompatibility::Undetermined;
        }

        case EResolutionCase::ReferenceBinding:
        {
            const auto result = MakeReferenceBinding(requested, candidate.Contribution);

            return result && &result->first.Signature() == &requested.Signature() &&
                   &result->second.Descriptor() == &descriptor;
        }

        case EResolutionCase::CreateBinding:
        {
            const auto result = ContributionBinding::Create(requested, candidate.Contribution);

            return result && &result->RequestedContract().Signature() == &requested.Signature() &&
                   &result->Contribution().Descriptor() == &descriptor;
        }

        case EResolutionCase::CheckBinding:
            return context.Binding.CheckAssociations().has_value();

        case EResolutionCase::AssessMandatory:
            return contributions::AssessContribution(context.Mandatory,
                                                     context.MandatoryRequirements) ==
                   EResolutionEligibility::Eligible;

        case EResolutionCase::ExplicitHit:
        {
            const auto result = ResolveExplicit(context.Available, descriptor.Id(),
                                                descriptor.Version(), context.Requirements);

            return result && &result->Contribution.Descriptor() == &descriptor;
        }

        case EResolutionCase::ExplicitMiss:
        {
            const auto result = ResolveExplicit(context.Available, context.Missing,
                                                descriptor.Version(), context.Requirements);

            return !result && result.error() == make_error_code(EErrorCode::NotFound);
        }

        case EResolutionCase::AutomaticUnique:
        {
            auto requirements = context.Requirements;
            requirements.Query.Version = descriptor.Version();

            const auto result = ResolveAutomatic(context.Available, requirements);

            return result && &result->Contribution.Descriptor() == &descriptor;
        }

        case EResolutionCase::AutomaticAmbiguous:
        {
            const auto result = ResolveAutomatic(context.Available, context.Requirements);

            if (context.Available.size() == 1)
            {
                return result && &result->Contribution.Descriptor() == &descriptor;
            }

            return !result && result.error() == make_error_code(EErrorCode::Ambiguous);
        }

        case EResolutionCase::AutomaticPreferred:
        {
            const auto result =
                ResolveAutomatic(context.Available, context.Requirements, PreferHigherMajor);

            return result && &result->Contribution.Descriptor() ==
                                 &context.Available.back().Contribution.Descriptor();
        }

        case EResolutionCase::AutomaticRejected:
        {
            const auto result = ResolveAutomatic(context.Unavailable, context.Requirements);

            return !result &&
                   result.error() == std::make_error_code(std::errc::operation_not_supported);
        }

        case EResolutionCase::AutomaticNoMatch:
        {
            auto requirements = context.Requirements;
            requirements.Query.Id = std::cref(context.Missing);

            const auto result = ResolveAutomatic(context.Available, requirements);

            return !result && result.error() == make_error_code(EErrorCode::NotFound);
        }
        }

        return false;
    }
} // namespace ue::benchmarks
