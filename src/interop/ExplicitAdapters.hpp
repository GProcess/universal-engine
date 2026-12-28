#pragma once

#include "BoundedData.hpp"

#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>

namespace ue::interop
{
    enum class EAdapterOperation
    {
        Identity,
        BytesToUtf8,
        Utf8ToBytes,
        GroupingProjection
    };

    // The caller selects all identities; incoming data cannot select a definition.
    struct SAdapterSelection
    {
        std::string_view Id;
        SVersion Version;
        SExpectedValue Source;
        SExpectedValue Target;
    };

    // Only trusted embedding code supplies definitions. A grouping projection
    // declares that its source records already denote valid grouping addends.
    struct SAdapterDefinition
    {
        SAdapterSelection Selection;
        EAdapterOperation Operation;
        information::SConversionGuarantees Guarantees;
    };

    namespace detail
    {
        [[nodiscard]] inline std::unexpected<std::error_code> UnsupportedAdapter() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        [[nodiscard]] inline TResult<void> ValidateAssociation(const SExpectedValue& value) noexcept
        {
            const boundary::SFrameView frame{value.SemanticId,
                                             RepresentationId(value.Representation),
                                             value.SemanticVersion,
                                             value.RepresentationVersion,
                                             {}};
            if (const auto size = boundary::EncodedSize(frame); !size)
            {
                return std::unexpected(size.error());
            }
            if (!EqualVersion(value.RepresentationVersion, {1, 0, 0}))
            {
                return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
            }
            return {};
        }

        [[nodiscard]] constexpr bool SameShape(const SExpectedValue& left,
                                               const SExpectedValue& right) noexcept
        {
            return left.SemanticId == right.SemanticId &&
                   left.Representation == right.Representation;
        }

        [[nodiscard]] constexpr bool SameAssociation(const SExpectedValue& left,
                                                     const SExpectedValue& right) noexcept
        {
            return SameShape(left, right) &&
                   EqualVersion(left.SemanticVersion, right.SemanticVersion) &&
                   EqualVersion(left.RepresentationVersion, right.RepresentationVersion);
        }

        [[nodiscard]] inline TResult<const SAdapterDefinition*>
        SelectAdapter(std::span<const SAdapterDefinition> definitions,
                      const SAdapterSelection& selection) noexcept
        {
            if (!boundary::detail::ValidIdentity(selection.Id))
            {
                return Invalid();
            }
            if (const auto valid = ValidateAssociation(selection.Source); !valid)
            {
                return std::unexpected(valid.error());
            }
            if (const auto valid = ValidateAssociation(selection.Target); !valid)
            {
                return std::unexpected(valid.error());
            }
            const SAdapterDefinition* selected = nullptr;
            bool versionMismatch = false;
            for (const auto& definition : definitions)
            {
                const auto& candidate = definition.Selection;
                if (candidate.Id != selection.Id ||
                    !SameShape(candidate.Source, selection.Source) ||
                    !SameShape(candidate.Target, selection.Target))
                {
                    continue;
                }
                if (!EqualVersion(candidate.Version, selection.Version) ||
                    !SameAssociation(candidate.Source, selection.Source) ||
                    !SameAssociation(candidate.Target, selection.Target))
                {
                    versionMismatch = true;
                    continue;
                }
                if (selected)
                {
                    return Invalid();
                }
                selected = &definition;
            }
            if (selected)
            {
                return selected;
            }
            if (versionMismatch)
            {
                return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
            }
            return Invalid();
        }

        [[nodiscard]] inline TResult<void>
        CheckAdapter(const SAdapterDefinition& definition,
                     information::SConversionPolicy policy) noexcept
        {
            using information::EConversionPreservation;
            using information::EConversionReversibility;
            const auto& source = definition.Selection.Source;
            const auto& target = definition.Selection.Target;
            const auto sameSemantic = source.SemanticId == target.SemanticId &&
                                      EqualVersion(source.SemanticVersion, target.SemanticVersion);
            bool projection = false;
            switch (definition.Operation)
            {
            case EAdapterOperation::Identity:
                if (!SameAssociation(source, target))
                {
                    return Invalid();
                }
                break;
            case EAdapterOperation::BytesToUtf8:
                if (!sameSemantic || source.Representation != ERepresentation::Bytes ||
                    target.Representation != ERepresentation::Utf8)
                {
                    return Invalid();
                }
                break;
            case EAdapterOperation::Utf8ToBytes:
                if (!sameSemantic || source.Representation != ERepresentation::Utf8 ||
                    target.Representation != ERepresentation::Bytes)
                {
                    return Invalid();
                }
                break;
            case EAdapterOperation::GroupingProjection:
                if (source.SemanticId == target.SemanticId ||
                    source.Representation != ERepresentation::KeyedUInt64 ||
                    target.Representation != ERepresentation::KeyedUInt64)
                {
                    return Invalid();
                }
                projection = true;
                break;
            default:
                return UnsupportedAdapter();
            }
            const auto& guarantees = definition.Guarantees;
            if (!guarantees.IsValid() ||
                guarantees.Preservation != (projection ? EConversionPreservation::Lossy
                                                       : EConversionPreservation::Lossless) ||
                guarantees.Reversibility != (projection ? EConversionReversibility::Irreversible
                                                        : EConversionReversibility::Reversible))
            {
                return Invalid();
            }
            if (projection && (!policy.AllowLossy || policy.RequireReversible))
            {
                return UnsupportedAdapter();
            }
            return {};
        }

        [[nodiscard]] inline TResult<boundary::SFrameView> PrepareAdaptation(
            const boundary::SFrameView& source, std::span<const SAdapterDefinition> definitions,
            const SAdapterSelection& selection, information::SConversionPolicy policy) noexcept
        {
            const auto definition = SelectAdapter(definitions, selection);
            if (!definition)
            {
                return std::unexpected(definition.error());
            }
            if (const auto allowed = CheckAdapter(**definition, policy); !allowed)
            {
                return std::unexpected(allowed.error());
            }
            if (const auto valid = ValidateValue(source, selection.Source); !valid)
            {
                return std::unexpected(valid.error());
            }
            const boundary::SFrameView target{
                selection.Target.SemanticId, RepresentationId(selection.Target.Representation),
                selection.Target.SemanticVersion, selection.Target.RepresentationVersion,
                source.Payload};
            if (const auto valid = ValidateValue(target, selection.Target); !valid)
            {
                return std::unexpected(valid.error());
            }
            return target;
        }

        [[nodiscard]] inline bool SelectionOverlaps(const SAdapterSelection& selection,
                                                    std::span<const std::byte> output) noexcept
        {
            return Overlaps(Bytes(selection.Id), output) ||
                   Overlaps(Bytes(selection.Source.SemanticId), output) ||
                   Overlaps(Bytes(selection.Target.SemanticId), output);
        }
    } // namespace detail

    // All borrowed input, selection and catalogue storage must remain immutable.
    // No output is published on failure, including when output aliases metadata.
    [[nodiscard]] inline TResult<std::size_t>
    AdaptValue(const boundary::SFrameView& source, std::span<const SAdapterDefinition> definitions,
               const SAdapterSelection& selection, std::span<std::byte> output,
               information::SConversionPolicy policy = {}) noexcept
    {
        const auto target = detail::PrepareAdaptation(source, definitions, selection, policy);
        if (!target)
        {
            return std::unexpected(target.error());
        }
        if (detail::Overlaps(std::as_bytes(std::span{&source, 1}), output) ||
            detail::Overlaps(std::as_bytes(std::span{&selection, 1}), output) ||
            detail::Overlaps(std::as_bytes(definitions), output) ||
            detail::Overlaps(source.Payload, output) ||
            detail::Overlaps(detail::Bytes(source.SemanticId), output) ||
            detail::Overlaps(detail::Bytes(source.RepresentationId), output) ||
            detail::SelectionOverlaps(selection, output))
        {
            return detail::Invalid();
        }
        for (const auto& definition : definitions)
        {
            if (detail::SelectionOverlaps(definition.Selection, output))
            {
                return detail::Invalid();
            }
        }
        // Both payloads were validated above; avoid a second target validation pass.
        return boundary::EncodeFrame(*target, output);
    }

    // Explicit ownership transfer: retain the complete target frame, not a view.
    [[nodiscard]] inline TResult<std::vector<std::byte>>
    CopyAdaptedValue(const boundary::SFrameView& source,
                     std::span<const SAdapterDefinition> definitions,
                     const SAdapterSelection& selection, information::SConversionPolicy policy = {})
    {
        const auto target = detail::PrepareAdaptation(source, definitions, selection, policy);
        if (!target)
        {
            return std::unexpected(target.error());
        }
        return CopyValue(*target, selection.Target);
    }
} // namespace ue::interop
