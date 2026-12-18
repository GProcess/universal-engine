#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <expected>
#include <functional>
#include <system_error>
#include <utility>

namespace ue::information
{
    enum class EConversionPreservation
    {
        Undetermined,
        Lossless,
        Lossy,
        Conditional
    };

    enum class EConversionReversibility
    {
        Undetermined,
        Reversible,
        Irreversible,
        Conditional
    };

    struct SConversionGuarantees
    {
        EConversionPreservation Preservation = EConversionPreservation::Undetermined;

        EConversionReversibility Reversibility = EConversionReversibility::Undetermined;

        [[nodiscard]] constexpr bool IsValid() const noexcept
        {
            switch (Preservation)
            {
            case EConversionPreservation::Undetermined:
            case EConversionPreservation::Lossless:
            case EConversionPreservation::Lossy:
            case EConversionPreservation::Conditional:
                break;

            default:
                return false;
            }

            switch (Reversibility)
            {
            case EConversionReversibility::Undetermined:
            case EConversionReversibility::Reversible:
            case EConversionReversibility::Irreversible:
            case EConversionReversibility::Conditional:
                break;

            default:
                return false;
            }

            return true;
        }
    };

    class ConversionDescriptor final
    {
    public:
        ConversionDescriptor(const ConversionDescriptor&) = default;
        ConversionDescriptor(ConversionDescriptor&&) noexcept = default;

        ConversionDescriptor& operator=(const ConversionDescriptor&) = delete;

        ConversionDescriptor& operator=(ConversionDescriptor&&) = delete;

        [[nodiscard]] static TResult<ConversionDescriptor>
        Create(ConversionId id, SVersion version,
               std::reference_wrapper<const NativeRepresentation> source,
               std::reference_wrapper<const NativeRepresentation> target,
               SConversionGuarantees guarantees = {})
        {
            if (!id.HasValue() || !source.get().HasValue() || !target.get().HasValue() ||
                !guarantees.IsValid())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return ConversionDescriptor{std::move(id), version, source.get(), target.get(),
                                        guarantees};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue();
        }

        [[nodiscard]] const ConversionId& Id() const& noexcept
        {
            return Id_;
        }

        const ConversionId& Id() const&& = delete;

        [[nodiscard]] SVersion Version() const noexcept
        {
            return Version_;
        }

        [[nodiscard]] SConversionGuarantees Guarantees() const noexcept
        {
            return Guarantees_;
        }

        [[nodiscard]] const NativeRepresentation* Source() const noexcept
        {
            return HasValue() ? Source_ : nullptr;
        }

        [[nodiscard]] const NativeRepresentation* Target() const noexcept
        {
            return HasValue() ? Target_ : nullptr;
        }

        [[nodiscard]] bool MatchesEndpoints(const NativeRepresentation& source,
                                            const NativeRepresentation& target) const noexcept
        {
            return HasValue() && source.HasValue() && target.HasValue() && Source_ == &source &&
                   Target_ == &target;
        }

    private:
        ConversionDescriptor(ConversionId id, SVersion version, const NativeRepresentation& source,
                             const NativeRepresentation& target,
                             SConversionGuarantees guarantees) noexcept
            : Id_(std::move(id)), Version_(version), Guarantees_(guarantees), Source_(&source),
              Target_(&target)
        {
        }

        ConversionId Id_;
        SVersion Version_;
        SConversionGuarantees Guarantees_;

        const NativeRepresentation* Source_;
        const NativeRepresentation* Target_;
    };
} // namespace ue::information
