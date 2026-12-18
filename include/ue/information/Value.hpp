#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/ValueView.hpp>

#include <concepts>
#include <expected>
#include <memory>
#include <new>
#include <system_error>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace ue::information
{
    class Value final
    {
    private:
        using CopyOperation = void* (*)(const void*);

        struct SOperations
        {
            const std::type_info* NativeType;
            void (*Destroy)(void*) noexcept;
            CopyOperation Copy;
        };

        struct SDeleter
        {
            const SOperations* Operations;

            void operator()(void* value) const noexcept
            {
                Operations->Destroy(value);
            }
        };

        using Storage = std::unique_ptr<void, SDeleter>;

        template <CNativeObject ValueType, bool CopyEnabled>
        static constexpr CopyOperation GetCopyOperation() noexcept
        {
            if constexpr (CopyEnabled)
            {
                return [](const void* value) -> void*
                { return new ValueType(*static_cast<const ValueType*>(value)); };
            }
            else
            {
                return nullptr;
            }
        }

        template <CNativeObject ValueType, bool CopyEnabled>
        static const SOperations& GetOperations() noexcept
        {
            static const SOperations operations{&typeid(ValueType), [](void* value) noexcept
                                                { delete static_cast<ValueType*>(value); },
                                                GetCopyOperation<ValueType, CopyEnabled>()};

            return operations;
        }

        Value(void* value, const SOperations& operations) noexcept
            : Storage_(value, SDeleter{&operations})
        {
        }

        template <CNativeObject ValueType, bool CopyEnabled, typename... ArgumentTypes>
        static Value MakeImpl(ArgumentTypes&&... arguments)
        {
            const auto& operations = GetOperations<ValueType, CopyEnabled>();

            auto object = std::make_unique<ValueType>(std::forward<ArgumentTypes>(arguments)...);

            if (!object)
            {
                throw std::bad_alloc{};
            }

            return Value{object.release(), operations};
        }

        Storage Storage_{nullptr, SDeleter{nullptr}};

    public:
        Value() noexcept = default;

        Value(const Value&) = delete;
        Value& operator=(const Value&) = delete;

        Value(Value&&) noexcept = default;
        Value& operator=(Value&&) noexcept = default;

        ~Value() = default;

        template <CNativeObject ValueType, typename... ArgumentTypes>
            requires(!std::is_array_v<ValueType> &&
                     std::constructible_from<ValueType, ArgumentTypes...>)
        [[nodiscard]] static Value Make(ArgumentTypes&&... arguments)
        {
            return MakeImpl<ValueType, false>(std::forward<ArgumentTypes>(arguments)...);
        }

        template <CNativeObject ValueType, typename... ArgumentTypes>
            requires(!std::is_array_v<ValueType> &&
                     std::constructible_from<ValueType, ArgumentTypes...> &&
                     std::constructible_from<ValueType, const ValueType&>)
        [[nodiscard]] static Value MakeCopyable(ArgumentTypes&&... arguments)
        {
            return MakeImpl<ValueType, true>(std::forward<ArgumentTypes>(arguments)...);
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Storage_ != nullptr;
        }

        [[nodiscard]] const std::type_info* NativeType() const noexcept
        {
            return HasValue() ? Storage_.get_deleter().Operations->NativeType : nullptr;
        }

        [[nodiscard]] bool CanClone() const noexcept
        {
            return HasValue() && Storage_.get_deleter().Operations->Copy != nullptr;
        }

        [[nodiscard]] TResult<Value> Clone() const
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            const auto& operations = *Storage_.get_deleter().Operations;

            if (operations.Copy == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            auto* object = operations.Copy(Storage_.get());

            if (object == nullptr)
            {
                throw std::bad_alloc{};
            }

            return Value{object, operations};
        }

        [[nodiscard]] ValueView AsReadOnly() const& noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return ValueView{Storage_.get(), *NativeType()};
        }

        ValueView AsReadOnly() const&& = delete;

        [[nodiscard]] MutableValueView AsMutable() & noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return MutableValueView{Storage_.get(), *NativeType()};
        }

        void Reset() noexcept
        {
            Storage_.reset();
        }
    };
} // namespace ue::information
