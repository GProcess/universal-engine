#pragma once

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <expected>
#include <system_error>

namespace ue::extension::detail
{
    class NativeCompositionAccess;
}

namespace ue::invocation
{
    class ProtectedEffectAccess;

    using ProtectedInvocationOperation = TResult<void> (*)(information::ValueView,
                                                           contract::ArgumentSequenceView,
                                                           ProtectedEffectAccess&,
                                                           InvocationOutputWriter&);

    class ProtectedInvocationEndpoint final
    {
    public:
        ProtectedInvocationEndpoint(const ProtectedInvocationEndpoint&) noexcept = default;
        ProtectedInvocationEndpoint(ProtectedInvocationEndpoint&&) noexcept = default;
        ProtectedInvocationEndpoint& operator=(const ProtectedInvocationEndpoint&) = delete;
        ProtectedInvocationEndpoint& operator=(ProtectedInvocationEndpoint&&) = delete;

        [[nodiscard]] static TResult<ProtectedInvocationEndpoint>
        Create(authority::EffectBindings effects, ProtectedInvocationOperation operation,
               information::ValueView state = {}) noexcept
        {
            if (operation == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            if (const auto checked = effects.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return ProtectedInvocationEndpoint{effects, operation, state};
        }

        [[nodiscard]] const authority::EffectBindings& Effects() const& noexcept
        {
            return Effects_;
        }

        const authority::EffectBindings& Effects() const&& = delete;

        [[nodiscard]] ProtectedInvocationOperation Operation() const noexcept
        {
            return Operation_;
        }

        [[nodiscard]] information::ValueView State() const noexcept
        {
            return State_;
        }

    private:
        ProtectedInvocationEndpoint(authority::EffectBindings effects,
                                    ProtectedInvocationOperation operation,
                                    information::ValueView state) noexcept
            : Effects_(effects), Operation_(operation), State_(state)
        {
        }

        authority::EffectBindings Effects_;
        ProtectedInvocationOperation Operation_;
        information::ValueView State_;
    };

    using ProtectedInvocationAdmissionOperation =
        TResult<void> (*)(const contributions::ContributionBinding&,
                          const ProtectedInvocationEndpoint&, contract::ArgumentSequenceView,
                          authority::AuthorityScopeView, contract::SArgumentValidationPolicy);

    using ProtectedInvocationPropertyAssessmentOperation =
        TResult<contract::SPropertyAssessment> (*)(const ProtectedInvocationEndpoint&,
                                                   const contract::ContractDescriptor&,
                                                   const contract::ContractProperty&,
                                                   contract::ArgumentSequenceView);

    struct SProtectedInvocationPolicy
    {
        ProtectedInvocationAdmissionOperation Admit = nullptr;
        ProtectedInvocationPropertyAssessmentOperation AssessProperty = nullptr;
        contract::SArgumentValidationPolicy Arguments = {};
    };

    // Scoped to one synchronous call. Not an authority issuer or a raw target accessor.
    class ProtectedEffectAccess final
    {
    public:
        ProtectedEffectAccess(const ProtectedEffectAccess&) = delete;
        ProtectedEffectAccess(ProtectedEffectAccess&&) = delete;
        ProtectedEffectAccess& operator=(const ProtectedEffectAccess&) = delete;
        ProtectedEffectAccess& operator=(ProtectedEffectAccess&&) = delete;

        [[nodiscard]] TResult<void> Perform(const authority::ProtectedOperation& operation,
                                            information::ValueView request,
                                            information::MutableValueView response)
        {
            if (Failure_)
            {
                return std::unexpected(Failure_);
            }

            for (const auto& binding : Effects_->Bindings())
            {
                auto& associated = binding.Operation.get();

                if (&associated != &operation)
                {
                    continue;
                }

                if (const auto checked = associated.CheckRequest(request, response); !checked)
                {
                    return Refuse(checked.error());
                }

                try
                {
                    if (const auto checked = Effects_->CheckEffectAuthority(associated, Scope_);
                        !checked)
                    {
                        return Refuse(checked.error());
                    }
                }
                catch (...)
                {
                    // A caught authority-check exception cannot enable later effects.
                    Failure_ = make_error_code(EErrorCode::InvalidState);
                    throw;
                }

                // Authorized operational errors are not enforcement refusals.
                const auto executed = associated.Execute(request, response);

                if (!executed && !executed.error())
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }

                return executed;
            }

            return Refuse(std::make_error_code(std::errc::operation_not_supported));
        }

    private:
        friend class ue::extension::detail::NativeCompositionAccess;
        friend InvocationResult InvokeProtected(const contributions::ContributionBinding&,
                                                const ProtectedInvocationEndpoint&,
                                                contract::ArgumentSequenceView,
                                                authority::AuthorityScopeView,
                                                SProtectedInvocationPolicy);

        ProtectedEffectAccess(const authority::EffectBindings& effects,
                              authority::AuthorityScopeView scope) noexcept
            : Effects_(&effects), Scope_(scope)
        {
        }

        [[nodiscard]] TResult<void> Refuse(std::error_code error) noexcept
        {
            if (!Failure_)
            {
                Failure_ = error ? error : make_error_code(EErrorCode::InvalidState);
            }

            return std::unexpected(Failure_);
        }

        const authority::EffectBindings* Effects_;
        authority::AuthorityScopeView Scope_;
        std::error_code Failure_;
    };

    // Host admission is independent of held authority and property assessment.
    // Trusted callbacks must not bypass mediation. No borrowed view may escape.
    [[nodiscard]] inline InvocationResult
    InvokeProtected(const contributions::ContributionBinding& binding,
                    const ProtectedInvocationEndpoint& endpoint,
                    contract::ArgumentSequenceView inputs, authority::AuthorityScopeView scope,
                    SProtectedInvocationPolicy policy = {})
    {
        const auto& effects = endpoint.Effects();

        if (const auto checked = effects.CheckBinding(binding); !checked)
        {
            return detail::InvocationFailure(EInvocationPhase::Admission, checked.error());
        }

        if (const auto checked = contract::CheckInputs(binding.RequestedContract().Signature(),
                                                       inputs, policy.Arguments);
            !checked)
        {
            return detail::InvocationFailure(EInvocationPhase::Admission, checked.error());
        }

        if (policy.Admit == nullptr)
        {
            return detail::InvocationFailure(EInvocationPhase::Admission,
                                             std::make_error_code(std::errc::permission_denied));
        }

        if (const auto admitted = policy.Admit(binding, endpoint, inputs, scope, policy.Arguments);
            !admitted)
        {
            return detail::InvocationFailure(EInvocationPhase::Admission, admitted.error());
        }

        if (const auto authorized = effects.CheckAuthority(scope); !authorized)
        {
            return detail::InvocationFailure(EInvocationPhase::Admission, authorized.error());
        }

        return detail::InvokeAdmitted(
            binding, endpoint, inputs, policy,
            [&endpoint, &effects, inputs, scope](InvocationOutputWriter& writer) -> TResult<void>
            {
                ProtectedEffectAccess access{effects, scope};
                const auto executed =
                    endpoint.Operation()(endpoint.State(), inputs, access, writer);

                if (!executed)
                {
                    return executed;
                }

                if (access.Failure_)
                {
                    return std::unexpected(access.Failure_);
                }

                return {};
            });
    }
} // namespace ue::invocation
