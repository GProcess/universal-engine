#pragma once

#include <ue/contract/ContractDeclarations.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <expected>
#include <functional>
#include <system_error>
#include <typeinfo>
#include <utility>

namespace ue::invocation
{
    class ProtectedEffectAccess;
}

namespace ue::authority
{
    // Trusted host association. Owns the target and borrows stable declarations.
    // Moving the association invalidates its former identity; grants do not follow.
    class ProtectedOperation final
    {
    private:
        using TargetCheck = TResult<void> (*)(information::ValueView);
        using NativeOperation = TResult<void> (*)(information::MutableValueView,
                                                  information::ValueView,
                                                  information::MutableValueView);

        [[nodiscard]] static bool
        ContainsProperty(const contract::ContractDeclarations& declarations,
                         const contract::ContractProperty* expected,
                         contract::EContractPropertyKind kind) noexcept
        {
            if (!declarations.HasValue() || !declarations.Descriptor()->HasValue())
            {
                return false;
            }

            for (const auto& property : declarations.Properties())
            {
                if (&property == expected && property.HasValue() && property.Kind() == kind)
                {
                    return true;
                }
            }

            return false;
        }

        ProtectedOperation(const contract::ContractDeclarations& declarations,
                           const contract::ContractProperty& effect, information::Value target,
                           TargetCheck check, NativeOperation operation,
                           const std::type_info& requestType,
                           const std::type_info& responseType) noexcept
            : Declarations_(&declarations), Effect_(&effect), Target_(std::move(target)),
              Check_(check), Operation_(operation), RequestType_(&requestType),
              ResponseType_(&responseType)
        {
        }

        friend class ue::invocation::ProtectedEffectAccess;

        // Only the mediated effect interface may enter this implementation.
        // Its authority checks must precede this call.
        [[nodiscard]] TResult<void> Execute(information::ValueView request,
                                            information::MutableValueView response)
        {
            if (const auto checked = CheckRequest(request, response); !checked)
            {
                return checked;
            }

            return Operation_(Target_.AsMutable(), request, response);
        }

        const contract::ContractDeclarations* Declarations_;
        const contract::ContractProperty* Effect_;
        information::Value Target_;
        TargetCheck Check_;
        NativeOperation Operation_;
        const std::type_info* RequestType_;
        const std::type_info* ResponseType_;

    public:
        ProtectedOperation(const ProtectedOperation&) = delete;
        ProtectedOperation(ProtectedOperation&&) noexcept = default;
        ProtectedOperation& operator=(const ProtectedOperation&) = delete;
        ProtectedOperation& operator=(ProtectedOperation&&) = delete;

        // CheckTargetOperation must be observational and must not perform
        // protected effects. Both functions belong to the trusted host boundary.
        template <information::CNativeObject TargetType, information::CNativeObject RequestType,
                  information::CNativeObject ResponseType,
                  TResult<void> (*CheckTargetOperation)(const TargetType&),
                  TResult<void> (*ExecuteOperation)(TargetType&, const RequestType&, ResponseType&)>
            requires(CheckTargetOperation != nullptr && ExecuteOperation != nullptr)
        [[nodiscard]] static TResult<ProtectedOperation>
        Create(std::reference_wrapper<const contract::ContractDeclarations> declarations,
               std::reference_wrapper<const contract::ContractProperty> effect,
               information::Value target)
        {
            if (target.AsReadOnly().TryGet<TargetType>() == nullptr ||
                !ContainsProperty(declarations.get(), &effect.get(),
                                  contract::EContractPropertyKind::Effect))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            ProtectedOperation association{
                declarations.get(),
                effect.get(),
                std::move(target),
                [](information::ValueView value) -> TResult<void>
                {
                    const auto* typed = value.TryGet<TargetType>();

                    if (typed == nullptr)
                    {
                        return std::unexpected(make_error_code(EErrorCode::InvalidState));
                    }

                    return CheckTargetOperation(*typed);
                },
                [](information::MutableValueView value, information::ValueView request,
                   information::MutableValueView response) -> TResult<void>
                {
                    auto* typedTarget = value.TryGet<TargetType>();
                    const auto* typedRequest = request.TryGet<RequestType>();
                    auto* typedResponse = response.TryGet<ResponseType>();

                    if (typedTarget == nullptr)
                    {
                        return std::unexpected(make_error_code(EErrorCode::InvalidState));
                    }

                    if (typedRequest == nullptr || typedResponse == nullptr)
                    {
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                    }

                    return ExecuteOperation(*typedTarget, *typedRequest, *typedResponse);
                },
                typeid(RequestType),
                typeid(ResponseType)};

            if (const auto checked = association.CheckTarget(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return association;
        }

        [[nodiscard]] const contract::ContractDeclarations* Declarations() const noexcept
        {
            return Target_.HasValue() ? Declarations_ : nullptr;
        }

        [[nodiscard]] const contract::ContractProperty* Effect() const noexcept
        {
            return Target_.HasValue() ? Effect_ : nullptr;
        }

        // Structural checks execute no callback.
        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (!Target_.HasValue() ||
                !ContainsProperty(*Declarations_, Effect_, contract::EContractPropertyKind::Effect))
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            return {};
        }

        [[nodiscard]] TResult<void>
        CheckRequirement(const contract::ContractProperty& requirement) const noexcept
        {
            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            if (!ContainsProperty(*Declarations_, &requirement,
                                  contract::EContractPropertyKind::AuthorityRequirement))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return {};
        }

        [[nodiscard]] TResult<void>
        CheckRequest(information::ValueView request,
                     information::MutableValueView response) const noexcept
        {
            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            if (!request.HasValue() || !response.HasValue() ||
                *request.NativeType() != *RequestType_ || *response.NativeType() != *ResponseType_)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return {};
        }

        // Observes current target validity. No execution or authorization claim.
        [[nodiscard]] TResult<void> CheckTarget() const
        {
            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto checked = Check_(Target_.AsReadOnly());

            if (!checked && !checked.error())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            return checked;
        }
    };
} // namespace ue::authority
