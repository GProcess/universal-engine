#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <expected>
#include <system_error>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace ue::information
{
    class NativeConversion final
    {
    private:
        using ConversionOperation = TResult<Value> (*)(ValueView);
        using AssessmentOperation = TResult<SConversionGuarantees> (*)(ValueView);

    public:
        NativeConversion(const NativeConversion&) = default;
        NativeConversion(NativeConversion&&) noexcept = default;

        NativeConversion& operator=(const NativeConversion&) = delete;
        NativeConversion& operator=(NativeConversion&&) = delete;

        template <CNativeObject SourceType, CNativeObject TargetType,
                  TResult<Value> (&Converter)(const SourceType&)>
            requires(!std::is_array_v<TargetType> && std::is_nothrow_destructible_v<TargetType>)
        [[nodiscard]] static TResult<NativeConversion> Create(ConversionDescriptor descriptor)
        {
            const auto* source = descriptor.Source();
            const auto* target = descriptor.Target();

            if (source == nullptr || target == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            const std::type_info* sourceType = source->NativeType();
            const std::type_info* targetType = target->NativeType();

            if (sourceType == nullptr || targetType == nullptr ||
                *sourceType != typeid(SourceType) || *targetType != typeid(TargetType))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return NativeConversion{std::move(descriptor), [](ValueView value) -> TResult<Value>
                                    {
                                        const auto* native = value.TryGet<SourceType>();

                                        if (native == nullptr)
                                        {
                                            return std::unexpected(
                                                std::make_error_code(std::errc::invalid_argument));
                                        }

                                        return Converter(*native);
                                    }};
        }

        template <CNativeObject SourceType, CNativeObject TargetType,
                  TResult<Value> (&Converter)(const SourceType&),
                  TResult<SConversionGuarantees> (&Assessor)(const SourceType&)>
            requires(!std::is_array_v<TargetType> && std::is_nothrow_destructible_v<TargetType>)
        [[nodiscard]] static TResult<NativeConversion>
        CreateAssessed(ConversionDescriptor descriptor)
        {
            const auto guarantees = descriptor.Guarantees();

            if (guarantees.Preservation != EConversionPreservation::Conditional &&
                guarantees.Reversibility != EConversionReversibility::Conditional)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            auto created = Create<SourceType, TargetType, Converter>(std::move(descriptor));

            if (!created)
            {
                return std::unexpected(created.error());
            }

            created->Assess_ = [](ValueView value) -> TResult<SConversionGuarantees>
            {
                const auto* native = value.TryGet<SourceType>();

                if (native == nullptr)
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                return Assessor(*native);
            };

            return created;
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Descriptor_.HasValue();
        }

        [[nodiscard]] bool CanAssess() const noexcept
        {
            return HasValue() && Assess_ != nullptr;
        }

        [[nodiscard]] const ConversionDescriptor& Descriptor() const& noexcept
        {
            return Descriptor_;
        }

        const ConversionDescriptor& Descriptor() const&& = delete;

        [[nodiscard]] TResult<void> CheckRequirements(SConversionPolicy policy = {}) const noexcept
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            const auto* source = Descriptor_.Source();
            const auto* target = Descriptor_.Target();

            if (!source->HasValue() || !target->HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (!AcceptsGuarantees(Descriptor_.Guarantees(), policy, CanAssess()))
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            if ((policy.RequireSourceValidation && !source->CanValidate()) ||
                (policy.RequireTargetValidation && !target->CanValidate()))
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            return {};
        }

        [[nodiscard]] TResult<SemanticValue> Convert(SemanticValueView source,
                                                     SConversionPolicy policy = {}) const
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            const auto* sourceDefinition = Descriptor_.Source();
            const auto* targetDefinition = Descriptor_.Target();

            if (!sourceDefinition->HasValue() || !targetDefinition->HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (source.Association() != sourceDefinition ||
                !sourceDefinition->Matches(source.NativeView()))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            const auto requirements = CheckRequirements(policy);

            if (!requirements)
            {
                return std::unexpected(requirements.error());
            }

            auto guarantees = Descriptor_.Guarantees();

            if (sourceDefinition->CanValidate())
            {
                const auto validation = source.Validate();

                if (!validation)
                {
                    return std::unexpected(validation.error());
                }
            }

            const bool needsAssessment =
                guarantees.Preservation == EConversionPreservation::Conditional ||
                (policy.RequireReversible &&
                 guarantees.Reversibility == EConversionReversibility::Conditional);

            if (needsAssessment)
            {
                const auto assessed = Assess_(source.NativeView());

                if (!assessed)
                {
                    return std::unexpected(assessed.error());
                }

                if (!assessed->IsValid())
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                if (guarantees.Preservation == EConversionPreservation::Conditional)
                {
                    guarantees.Preservation = assessed->Preservation;
                }

                if (guarantees.Reversibility == EConversionReversibility::Conditional)
                {
                    guarantees.Reversibility = assessed->Reversibility;
                }

                if (!AcceptsGuarantees(guarantees, policy, false))
                {
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }
            }

            auto converted = Convert_(source.NativeView());

            if (!converted)
            {
                return std::unexpected(converted.error());
            }

            auto bound = SemanticValue::Bind(*targetDefinition, std::move(*converted));

            if (!bound)
            {
                return std::unexpected(bound.error());
            }

            if (targetDefinition->CanValidate())
            {
                const auto validation = bound->Validate();

                if (!validation)
                {
                    return std::unexpected(validation.error());
                }
            }

            return bound;
        }

    private:
        [[nodiscard]] static constexpr bool AcceptsGuarantees(SConversionGuarantees guarantees,
                                                              SConversionPolicy policy,
                                                              bool allowAssessment) noexcept
        {
            switch (guarantees.Preservation)
            {
            case EConversionPreservation::Lossless:
                break;

            case EConversionPreservation::Lossy:
                if (!policy.AllowLossy)
                {
                    return false;
                }

                break;

            case EConversionPreservation::Conditional:
                if (!allowAssessment)
                {
                    return false;
                }

                break;

            default:
                return false;
            }

            if (!policy.RequireReversible)
            {
                return true;
            }

            return guarantees.Reversibility == EConversionReversibility::Reversible ||
                   (allowAssessment &&
                    guarantees.Reversibility == EConversionReversibility::Conditional);
        }

        NativeConversion(ConversionDescriptor descriptor, ConversionOperation convert) noexcept
            : Descriptor_(std::move(descriptor)), Convert_(convert)
        {
        }

        ConversionDescriptor Descriptor_;
        ConversionOperation Convert_;
        AssessmentOperation Assess_ = nullptr;
    };
} // namespace ue::information
