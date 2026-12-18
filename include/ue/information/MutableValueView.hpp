#pragma once

#include <ue/information/ValueView.hpp>

#include <memory>
#include <typeinfo>

namespace ue::information
{
    class MutableValueView final
    {
    public:
        MutableValueView() noexcept = default;

        template <CNativeObject ValueType>
        [[nodiscard]] static MutableValueView Borrow(ValueType& value) noexcept
        {
            return MutableValueView{std::addressof(value), typeid(ValueType)};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Value_ != nullptr;
        }

        [[nodiscard]] const std::type_info* NativeType() const noexcept
        {
            return NativeType_;
        }

        template <CNativeObject ValueType> [[nodiscard]] ValueType* TryGet() const noexcept
        {
            if (NativeType_ == nullptr || *NativeType_ != typeid(ValueType))
            {
                return nullptr;
            }

            return static_cast<ValueType*>(Value_);
        }

        [[nodiscard]] ValueView AsReadOnly() const noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return ValueView{Value_, *NativeType_};
        }

    private:
        friend class Value;

        MutableValueView(void* value, const std::type_info& nativeType) noexcept
            : Value_(value), NativeType_(&nativeType)
        {
        }

        void* Value_ = nullptr;
        const std::type_info* NativeType_ = nullptr;
    };
} // namespace ue::information
