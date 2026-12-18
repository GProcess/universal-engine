#pragma once

#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/ValueView.hpp>

#include <expected>
#include <system_error>
#include <typeinfo>
#include <utility>

namespace ue::information
{
    class NativeRepresentation final
    {
    private:
        using ValidationOperation = TResult<void> (*)(ValueView);

    public:
        NativeRepresentation(const NativeRepresentation&) = default;
        NativeRepresentation(NativeRepresentation&&) noexcept = default;

        NativeRepresentation& operator=(const NativeRepresentation&) = delete;
        NativeRepresentation& operator=(NativeRepresentation&&) = delete;

        template <CNativeObject ValueType>
        [[nodiscard]] static TResult<NativeRepresentation>
        Create(RepresentationDescriptor descriptor)
        {
            if (!descriptor.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return NativeRepresentation{std::move(descriptor), typeid(ValueType), nullptr};
        }

        template <CNativeObject ValueType, TResult<void> (&Validator)(const ValueType&)>
        [[nodiscard]] static TResult<NativeRepresentation>
        CreateValidated(RepresentationDescriptor descriptor)
        {
            if (!descriptor.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return NativeRepresentation{
                std::move(descriptor), typeid(ValueType), [](ValueView value) -> TResult<void>
                {
                    const auto* native = value.TryGet<ValueType>();

                    if (native == nullptr)
                    {
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                    }

                    return Validator(*native);
                }};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Descriptor_.HasValue();
        }

        [[nodiscard]] const RepresentationDescriptor& Descriptor() const& noexcept
        {
            return Descriptor_;
        }

        const RepresentationDescriptor& Descriptor() const&& = delete;

        [[nodiscard]] const std::type_info* NativeType() const noexcept
        {
            return HasValue() ? NativeType_ : nullptr;
        }

        [[nodiscard]] bool Matches(ValueView value) const noexcept
        {
            const auto* expected = NativeType();
            const auto* actual = value.NativeType();

            return expected != nullptr && actual != nullptr && *expected == *actual;
        }

        [[nodiscard]] bool CanValidate() const noexcept
        {
            return HasValue() && Validate_ != nullptr;
        }

        [[nodiscard]] TResult<void> Validate(ValueView value) const
        {
            if (CanValidate())
            {
                return Validate_(value);
            }

            if (!Matches(value))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

    private:
        NativeRepresentation(RepresentationDescriptor descriptor, const std::type_info& nativeType,
                             ValidationOperation validate) noexcept
            : Descriptor_(std::move(descriptor)), NativeType_(&nativeType), Validate_(validate)
        {
        }

        RepresentationDescriptor Descriptor_;
        const std::type_info* NativeType_;
        ValidationOperation Validate_;
    };
} // namespace ue::information
