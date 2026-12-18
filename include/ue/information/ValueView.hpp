#pragma once

#include <concepts>
#include <memory>
#include <type_traits>
#include <typeinfo>

namespace ue::information
{
    template <typename ValueType>
    concept CNativeObject =
        std::is_object_v<ValueType> && std::same_as<ValueType, std::remove_cv_t<ValueType>> &&
        requires { sizeof(ValueType); };

    class ValueView final
    {
    public:
        ValueView() noexcept = default;

        template <typename ValueType>
            requires CNativeObject<std::remove_const_t<ValueType>>
        [[nodiscard]] static ValueView Borrow(ValueType& value) noexcept
        {
            return ValueView{std::addressof(value), typeid(std::remove_const_t<ValueType>)};
        }

        template <typename ValueType> static ValueView Borrow(const ValueType&&) = delete;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Value_ != nullptr;
        }

        [[nodiscard]] const std::type_info* NativeType() const noexcept
        {
            return NativeType_;
        }

        template <CNativeObject ValueType> [[nodiscard]] const ValueType* TryGet() const noexcept
        {
            if (NativeType_ == nullptr || *NativeType_ != typeid(ValueType))
            {
                return nullptr;
            }

            return static_cast<const ValueType*>(Value_);
        }

    private:
        friend class MutableValueView;
        friend class Value;

        ValueView(const void* value, const std::type_info& nativeType) noexcept
            : Value_(value), NativeType_(&nativeType)
        {
        }

        const void* Value_ = nullptr;
        const std::type_info* NativeType_ = nullptr;
    };
} // namespace ue::information
