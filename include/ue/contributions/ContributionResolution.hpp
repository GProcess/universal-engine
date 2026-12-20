#pragma once

#include <ue/Version.hpp>
#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/Identity.hpp>

#include <compare>
#include <expected>
#include <span>
#include <system_error>

namespace ue::contributions
{
    enum class EResolutionEligibility
    {
        Undetermined,
        Eligible,
        CriteriaMismatch,
        Unavailable,
        MissingContract,
        IncompatibleContract,
        AdaptationRequired,
        UnsatisfiedProperties
    };

    using ResolutionPropertyAssessmentOperation = TResult<contract::SPropertyAssessment> (*)(
        const SContributionRegistration&, const contract::ContractDescriptor&,
        const contract::ContractProperty&);

    struct SResolutionRequirements
    {
        contract::ContractView Contract;
        SContributionQuery Query = {};
        ResolutionPropertyAssessmentOperation AssessProperty = nullptr;
    };

    namespace detail
    {
        [[nodiscard]] inline TResult<void>
        CheckResolutionRequirements(const SResolutionRequirements& requirements) noexcept
        {
            if (!IsValidContributionQuery(requirements.Query))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            const auto comparison =
                contract::CompareContracts(requirements.Contract, requirements.Contract);

            if (!comparison)
            {
                return std::unexpected(comparison.error());
            }

            return {};
        }

        [[nodiscard]] inline TResult<void>
        CheckResolutionCandidate(const SContributionRegistration& candidate) noexcept
        {
            if (!IsValidContributionAvailability(candidate.Availability))
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            return candidate.Contribution.CheckAssociations();
        }

        // Requires a checked request and live candidate associations.
        [[nodiscard]] inline TResult<EResolutionEligibility>
        AssessCheckedContribution(const SContributionRegistration& candidate,
                                  const SResolutionRequirements& requirements)
        {
            if (!MatchesContributionQuery(candidate, requirements.Query))
            {
                return EResolutionEligibility::CriteriaMismatch;
            }

            if (candidate.Availability != EContributionAvailability::Available)
            {
                return EResolutionEligibility::Unavailable;
            }

            const auto offered = candidate.Contribution.Contract();

            if (!offered)
            {
                return EResolutionEligibility::MissingContract;
            }

            const auto comparison = contract::CompareContracts(requirements.Contract, *offered);

            if (!comparison)
            {
                return std::unexpected(comparison.error());
            }

            switch (comparison->DirectCompatibility)
            {
            case information::ECompatibility::Undetermined:
                return EResolutionEligibility::Undetermined;
            case information::ECompatibility::Incompatible:
                return EResolutionEligibility::IncompatibleContract;
            case information::ECompatibility::Adaptable:
                return EResolutionEligibility::AdaptationRequired;
            case information::ECompatibility::Compatible:
                break;
            default:
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (const auto* declarations = offered->Declarations(); declarations != nullptr)
            {
                const auto satisfied = declarations->AssessMandatoryProperties(
                    [&candidate, &requirements](const contract::ContractDescriptor& descriptor,
                                                const contract::ContractProperty& property)
                        -> TResult<contract::SPropertyAssessment>
                    {
                        if (requirements.AssessProperty == nullptr)
                        {
                            return contract::SPropertyAssessment{};
                        }

                        return requirements.AssessProperty(candidate, descriptor, property);
                    });

                if (!satisfied)
                {
                    return std::unexpected(satisfied.error());
                }

                if (!*satisfied)
                {
                    return EResolutionEligibility::UnsatisfiedProperties;
                }
            }

            return EResolutionEligibility::Eligible;
        }
    } // namespace detail

    // Assessment is a snapshot, not an authority grant or execution guarantee.
    // The caller must keep the scope and borrowed definitions stable during assessment.
    [[nodiscard]] inline TResult<EResolutionEligibility>
    AssessContribution(const SContributionRegistration& candidate,
                       const SResolutionRequirements& requirements)
    {
        if (const auto checked = detail::CheckResolutionRequirements(requirements); !checked)
        {
            return std::unexpected(checked.error());
        }

        if (const auto checked = detail::CheckResolutionCandidate(candidate); !checked)
        {
            return std::unexpected(checked.error());
        }

        return detail::AssessCheckedContribution(candidate, requirements);
    }

    // Exact key selection never substitutes another contribution.
    // Duplicate keys in a supplied scope are ambiguous before policy assessment.
    [[nodiscard]] inline TResult<SContributionRegistration>
    ResolveExplicit(std::span<const SContributionRegistration> candidates,
                    const information::ContributionId& id, SVersion version,
                    const SResolutionRequirements& requirements)
    {
        if (!id.HasValue())
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (const auto checked = detail::CheckResolutionRequirements(requirements); !checked)
        {
            return std::unexpected(checked.error());
        }

        const SContributionRegistration* match = nullptr;
        bool ambiguous = false;

        for (const auto& candidate : candidates)
        {
            if (const auto checked = detail::CheckResolutionCandidate(candidate); !checked)
            {
                return std::unexpected(checked.error());
            }

            const auto& descriptor = candidate.Contribution.Descriptor();

            if (descriptor.Id() == id && information::VersionsEqual(descriptor.Version(), version))
            {
                ambiguous = ambiguous || match != nullptr;
                match = &candidate;
            }
        }

        if (ambiguous)
        {
            return std::unexpected(make_error_code(EErrorCode::Ambiguous));
        }

        if (match == nullptr)
        {
            return std::unexpected(make_error_code(EErrorCode::NotFound));
        }

        const auto assessment = detail::AssessCheckedContribution(*match, requirements);

        if (!assessment)
        {
            return std::unexpected(assessment.error());
        }

        if (*assessment != EResolutionEligibility::Eligible)
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        return *match;
    }

    // Greater means the first candidate is preferred to the second.
    // A successful policy must define a stable strict weak ordering.
    using ResolutionPreferenceOperation = TResult<std::weak_ordering> (*)(
        const SContributionRegistration&, const SContributionRegistration&);

    [[nodiscard]] inline TResult<SContributionRegistration>
    ResolveAutomatic(std::span<const SContributionRegistration> candidates,
                     const SResolutionRequirements& requirements,
                     ResolutionPreferenceOperation prefer = nullptr)
    {
        if (const auto checked = detail::CheckResolutionRequirements(requirements); !checked)
        {
            return std::unexpected(checked.error());
        }

        for (const auto& candidate : candidates)
        {
            if (const auto checked = detail::CheckResolutionCandidate(candidate); !checked)
            {
                return std::unexpected(checked.error());
            }
        }

        const SContributionRegistration* best = nullptr;
        bool matchedCriteria = false;
        bool ambiguous = false;

        for (const auto& candidate : candidates)
        {
            const auto assessment = detail::AssessCheckedContribution(candidate, requirements);

            if (!assessment)
            {
                return std::unexpected(assessment.error());
            }

            if (*assessment == EResolutionEligibility::CriteriaMismatch)
            {
                continue;
            }

            matchedCriteria = true;

            if (*assessment != EResolutionEligibility::Eligible)
            {
                continue;
            }

            if (best == nullptr)
            {
                best = &candidate;
                continue;
            }

            if (prefer == nullptr)
            {
                ambiguous = true;
                continue;
            }

            const auto order = prefer(candidate, *best);

            if (!order)
            {
                return std::unexpected(order.error());
            }

            if (*order > 0)
            {
                best = &candidate;
                ambiguous = false;
            }
            else if (*order == 0)
            {
                ambiguous = true;
            }
        }

        if (best == nullptr)
        {
            if (!matchedCriteria)
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }

            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        if (ambiguous)
        {
            return std::unexpected(make_error_code(EErrorCode::Ambiguous));
        }

        return *best;
    }
} // namespace ue::contributions
