#pragma once

#include <ue/contract/ContractView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>

#include <expected>
#include <span>
#include <string_view>

namespace ue::contract
{
    struct SContractComparison
    {
        bool SameSignature = false;
        bool SameConditions = false;
        bool SameDeclarations = false;
        bool IdentityMatches = false;
        bool VersionMatches = false;

        information::ECompatibility InputCompatibility = information::ECompatibility::Undetermined;
        information::ECompatibility OutputCompatibility = information::ECompatibility::Undetermined;
        information::ECompatibility DirectCompatibility = information::ECompatibility::Undetermined;

        [[nodiscard]] bool HasMatchingAssociations() const noexcept
        {
            return SameSignature && SameConditions && SameDeclarations;
        }

        [[nodiscard]] bool HasMatchingMetadata() const noexcept
        {
            return IdentityMatches && VersionMatches;
        }
    };

    namespace detail
    {
        [[nodiscard]] inline bool
        HasValidContractInformation(std::span<const InformationRequirement> requirements) noexcept
        {
            for (const auto& requirement : requirements)
            {
                if (!requirement.HasValue() || !requirement.Representation()->HasValue())
                {
                    return false;
                }
            }

            return true;
        }

        [[nodiscard]] inline const InformationRequirement*
        FindContractInformation(std::span<const InformationRequirement> requirements,
                                std::string_view name) noexcept
        {
            for (const auto& requirement : requirements)
            {
                if (requirement.Name() == name)
                {
                    return &requirement;
                }
            }

            return nullptr;
        }

        // Source describes possible values; target describes accepted values.
        // All live associations must have been checked before comparison.
        [[nodiscard]] inline TResult<information::ECompatibility>
        CompareContractInformation(std::span<const InformationRequirement> source,
                                   std::span<const InformationRequirement> target) noexcept
        {
            using information::ECompatibility;

            auto compatibility = ECompatibility::Compatible;

            for (const auto& requirement : source)
            {
                const auto* accepted = FindContractInformation(target, requirement.Name());

                if (accepted == nullptr)
                {
                    return ECompatibility::Incompatible;
                }

                const auto comparison = information::CompareRepresentations(
                    *requirement.Representation(), *accepted->Representation());

                if (!comparison)
                {
                    return std::unexpected(comparison.error());
                }

                if (comparison->DirectCompatibility == ECompatibility::Incompatible)
                {
                    return ECompatibility::Incompatible;
                }

                if (comparison->DirectCompatibility != ECompatibility::Compatible)
                {
                    compatibility = ECompatibility::Undetermined;
                }
            }

            for (const auto& requirement : target)
            {
                if (requirement.IsRequired())
                {
                    const auto* provided = FindContractInformation(source, requirement.Name());

                    if (provided == nullptr || !provided->IsRequired())
                    {
                        return ECompatibility::Incompatible;
                    }
                }
            }

            return compatibility;
        }
    } // namespace detail

    // Compares requested-to-offered direct contract association without callbacks.
    // Structural compatibility alone does not establish semantic equivalence.
    [[nodiscard]] inline TResult<SContractComparison>
    CompareContracts(ContractView requested, ContractView offered) noexcept
    {
        using information::ECompatibility;

        if (const auto checked = requested.CheckAssociations(); !checked)
        {
            return std::unexpected(checked.error());
        }

        if (const auto checked = offered.CheckAssociations(); !checked)
        {
            return std::unexpected(checked.error());
        }

        const auto& request = requested.Signature();
        const auto& offer = offered.Signature();

        if (!detail::HasValidContractInformation(request.Inputs()) ||
            !detail::HasValidContractInformation(request.Outputs()) ||
            (&request != &offer && (!detail::HasValidContractInformation(offer.Inputs()) ||
                                    !detail::HasValidContractInformation(offer.Outputs()))))
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        SContractComparison comparison;
        comparison.SameSignature = &request == &offer;
        comparison.SameConditions = requested.Conditions() == offered.Conditions();
        comparison.SameDeclarations = requested.Declarations() == offered.Declarations();
        comparison.IdentityMatches = request.Descriptor().Id() == offer.Descriptor().Id();
        comparison.VersionMatches = information::VersionsEqual(request.Descriptor().Version(),
                                                               offer.Descriptor().Version());

        if (comparison.SameSignature)
        {
            comparison.InputCompatibility = ECompatibility::Compatible;
            comparison.OutputCompatibility = ECompatibility::Compatible;
        }
        else
        {
            const auto inputs =
                detail::CompareContractInformation(request.Inputs(), offer.Inputs());

            if (!inputs)
            {
                return std::unexpected(inputs.error());
            }

            const auto outputs =
                detail::CompareContractInformation(offer.Outputs(), request.Outputs());

            if (!outputs)
            {
                return std::unexpected(outputs.error());
            }

            comparison.InputCompatibility = *inputs;
            comparison.OutputCompatibility = *outputs;
        }

        if (comparison.HasMatchingAssociations())
        {
            comparison.DirectCompatibility = ECompatibility::Compatible;
        }
        else if (comparison.InputCompatibility == ECompatibility::Incompatible ||
                 comparison.OutputCompatibility == ECompatibility::Incompatible)
        {
            comparison.DirectCompatibility = ECompatibility::Incompatible;
        }

        return comparison;
    }
} // namespace ue::contract
