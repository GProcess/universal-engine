#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <expected>
#include <memory>
#include <system_error>
#include <utility>

namespace ue::information
{
    class SemanticValueView final
    {
    public:
        SemanticValueView() noexcept = default;

        [[nodiscard]] static TResult<SemanticValueView>
        Bind(const NativeRepresentation& association, ValueView value) noexcept
        {
            if (!association.Matches(value))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return SemanticValueView{association, value};
        }

        static TResult<SemanticValueView> Bind(const NativeRepresentation&&, ValueView) = delete;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Association_ != nullptr;
        }

        [[nodiscard]] const NativeRepresentation* Association() const noexcept
        {
            return Association_;
        }

        [[nodiscard]] ValueView NativeView() const noexcept
        {
            return View_;
        }

        [[nodiscard]] TResult<void> Validate() const
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            return Association_->Validate(View_);
        }

    private:
        friend class SemanticValue;

        SemanticValueView(const NativeRepresentation& association, ValueView value) noexcept
            : Association_(std::addressof(association)), View_(value)
        {
        }

        const NativeRepresentation* Association_ = nullptr;
        ValueView View_;
    };

    class SemanticValue final
    {
    public:
        SemanticValue() noexcept = default;

        SemanticValue(const SemanticValue&) = delete;
        SemanticValue& operator=(const SemanticValue&) = delete;

        SemanticValue(SemanticValue&& other) noexcept
            : Association_(std::exchange(other.Association_, nullptr)),
              Value_(std::move(other.Value_))
        {
        }

        SemanticValue& operator=(SemanticValue&& other) noexcept
        {
            if (this != &other)
            {
                Value_ = std::move(other.Value_);

                Association_ = std::exchange(other.Association_, nullptr);
            }

            return *this;
        }

        ~SemanticValue() = default;

        [[nodiscard]] static TResult<SemanticValue> Bind(const NativeRepresentation& association,
                                                         Value&& value) noexcept
        {
            if (!association.Matches(value.AsReadOnly()))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return SemanticValue{association, std::move(value)};
        }

        static TResult<SemanticValue> Bind(const NativeRepresentation&&, Value&&) = delete;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Association_ != nullptr;
        }

        [[nodiscard]] const NativeRepresentation* Association() const noexcept
        {
            return Association_;
        }

        [[nodiscard]] SemanticValueView AsReadOnly() const& noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return SemanticValueView{*Association_, Value_.AsReadOnly()};
        }

        SemanticValueView AsReadOnly() const&& = delete;

        [[nodiscard]] MutableValueView AsNativeMutable() & noexcept
        {
            return Value_.AsMutable();
        }

        [[nodiscard]] bool CanClone() const noexcept
        {
            return Value_.CanClone();
        }

        [[nodiscard]] TResult<void> Validate() const
        {
            return AsReadOnly().Validate();
        }

        [[nodiscard]] TResult<SemanticValue> Clone() const
        {
            auto cloned = Value_.Clone();

            if (!cloned)
            {
                return std::unexpected(cloned.error());
            }

            return SemanticValue{*Association_, std::move(*cloned)};
        }

        void Reset() noexcept
        {
            Association_ = nullptr;
            Value_.Reset();
        }

    private:
        SemanticValue(const NativeRepresentation& association, Value&& value) noexcept
            : Association_(std::addressof(association)), Value_(std::move(value))
        {
        }

        const NativeRepresentation* Association_ = nullptr;
        Value Value_;
    };
} // namespace ue::information
