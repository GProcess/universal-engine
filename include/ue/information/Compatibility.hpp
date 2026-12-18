#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <expected>
#include <system_error>
#include <typeinfo>

namespace ue::information
{
    enum class ECompatibility
    {
        Undetermined,
        Compatible,
        Adaptable,
        Incompatible
    };

    struct SRepresentationComparison
    {
        bool SameAssociation = false;

        bool SemanticIdentityMatches = false;
        bool SemanticVersionMatches = false;

        bool RepresentationIdentityMatches = false;
        bool RepresentationVersionMatches = false;

        ECompatibility NativeCompatibility = ECompatibility::Undetermined;

        ECompatibility DirectCompatibility = ECompatibility::Undetermined;

        [[nodiscard]] bool HasMatchingMetadata() const noexcept
        {
            return SemanticIdentityMatches && SemanticVersionMatches &&
                   RepresentationIdentityMatches && RepresentationVersionMatches;
        }
    };

    [[nodiscard]] constexpr bool VersionsEqual(SVersion first, SVersion second) noexcept
    {
        return first.Major == second.Major && first.Minor == second.Minor &&
               first.Patch == second.Patch;
    }

    [[nodiscard]] inline TResult<SRepresentationComparison>
    CompareRepresentations(const NativeRepresentation& source,
                           const NativeRepresentation& target) noexcept
    {
        const std::type_info* sourceType = source.NativeType();
        const std::type_info* targetType = target.NativeType();

        if (sourceType == nullptr || targetType == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto& sourceDescriptor = source.Descriptor();
        const auto& targetDescriptor = target.Descriptor();

        SRepresentationComparison comparison;

        comparison.SameAssociation = &source == &target;

        comparison.SemanticIdentityMatches =
            sourceDescriptor.SemanticId() == targetDescriptor.SemanticId();

        comparison.SemanticVersionMatches =
            VersionsEqual(sourceDescriptor.SemanticVersion(), targetDescriptor.SemanticVersion());

        comparison.RepresentationIdentityMatches = sourceDescriptor.Id() == targetDescriptor.Id();

        comparison.RepresentationVersionMatches =
            VersionsEqual(sourceDescriptor.Version(), targetDescriptor.Version());

        comparison.NativeCompatibility =
            *sourceType == *targetType ? ECompatibility::Compatible : ECompatibility::Incompatible;

        if (comparison.SameAssociation)
        {
            comparison.DirectCompatibility = ECompatibility::Compatible;
        }
        else if (comparison.NativeCompatibility == ECompatibility::Incompatible)
        {
            comparison.DirectCompatibility = ECompatibility::Incompatible;
        }

        return comparison;
    }
} // namespace ue::information
