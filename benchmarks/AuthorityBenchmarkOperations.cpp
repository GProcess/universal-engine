#include "AuthorityBenchmarkOperations.hpp"

#include <ue/information/MutableValueView.hpp>
#include <ue/information/Value.hpp>
#include <ue/invocation/Invocation.hpp>

#include <expected>
#include <system_error>

namespace ue::benchmarks
{
    TResult<void> CheckAuthorityTarget(const SAuthorityTarget& target)
    {
        if (target.Increment == 0)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    TResult<void> ExecuteAuthorityTarget(SAuthorityTarget& target, const std::uint64_t& request,
                                         std::uint64_t& response)
    {
        response = request + target.Increment;
        return {};
    }

    TResult<authority::ProtectedOperation>
    MakeAuthorityOperation(const contract::ContractDeclarations& declarations,
                           const contract::ContractProperty& effect)
    {
        return authority::ProtectedOperation::Create<SAuthorityTarget, std::uint64_t, std::uint64_t,
                                                     CheckAuthorityTarget, ExecuteAuthorityTarget>(
            declarations, effect, information::Value::Make<SAuthorityTarget>());
    }

    TResult<void> ExecuteProtectedScalar(information::ValueView state,
                                         contract::ArgumentSequenceView,
                                         invocation::ProtectedEffectAccess& access,
                                         invocation::InvocationOutputWriter&)
    {
        const auto* work = state.TryGet<SAuthorityWork*>();

        if (work == nullptr || *work == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        auto& current = **work;
        ++current.Calls;

        return access.Perform(*current.Operation, information::ValueView::Borrow(current.Request),
                              information::MutableValueView::Borrow(current.Response));
    }

    TResult<void> AdmitAuthorityInvocation(const contributions::ContributionBinding& binding,
                                           const invocation::ProtectedInvocationEndpoint& endpoint,
                                           contract::ArgumentSequenceView inputs,
                                           authority::AuthorityScopeView,
                                           contract::SArgumentValidationPolicy)
    {
        if (!inputs.empty() || endpoint.State().TryGet<SAuthorityWork*>() == nullptr ||
            &binding.Contribution().Descriptor() != &endpoint.Effects().Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    std::uint64_t RunAuthorityCase(EAuthorityCase operation,
                                   const SAuthorityBenchmarkContext& context, std::size_t iteration)
    {
        auto& work = context.Work;
        work.Request = static_cast<std::uint64_t>(iteration % 1024);
        work.Response = 0;
        work.Calls = 0;
        const auto expected = work.Request + 1;

        constexpr invocation::SProtectedInvocationPolicy policy{.Admit = AdmitAuthorityInvocation};

        switch (operation)
        {
        case EAuthorityCase::NativeOwner:
        {
            const auto target = information::Value::Make<SAuthorityTarget>();
            const auto* native = target.AsReadOnly().TryGet<SAuthorityTarget>();

            return native != nullptr && CheckAuthorityTarget(*native) ? 1 : 0;
        }
        case EAuthorityCase::ProtectedOwner:
        {
            const auto association = MakeAuthorityOperation(context.Declarations, context.Effect);
            return association && association->Effect() == &context.Effect ? 1 : 0;
        }
        case EAuthorityCase::IssueGrant:
        {
            const auto grant =
                authority::AuthorityGrant::Issue(context.Operation, context.Requirement);
            return grant && grant->Matches(context.Operation, context.Requirement) ? 1 : 0;
        }
        case EAuthorityCase::ControlledIssue:
        {
            const auto issued =
                authority::SControlledAuthority::Issue(context.Operation, context.Requirement);
            return issued && issued->Revoker.HasValue() &&
                           issued->Grant.IsApplicable(context.Operation, context.Requirement)
                       ? 1
                       : 0;
        }
        case EAuthorityCase::DelegateGrant:
        {
            const auto child = authority::SControlledAuthority::Delegate(context.One.front().get());
            return child && child->Revoker.HasValue() &&
                           child->Grant.IsApplicable(context.Operation, context.Requirement)
                       ? 1
                       : 0;
        }
        case EAuthorityCase::IssueAndRevoke:
        {
            auto issued =
                authority::SControlledAuthority::Issue(context.Operation, context.Requirement);
            return issued && issued->Revoker.Revoke() &&
                           !issued->Grant.IsApplicable(context.Operation, context.Requirement)
                       ? 1
                       : 0;
        }
        case EAuthorityCase::RevokeGrant:
            return context.Revoker != nullptr && context.Revoker->Revoke() &&
                           !context.One.front().get().IsApplicable(context.Operation,
                                                                   context.Requirement)
                       ? 1
                       : 0;
        case EAuthorityCase::Applicable:
        case EAuthorityCase::Inapplicable:
        {
            const auto applicable =
                context.One.front().get().IsApplicable(context.Operation, context.Requirement);
            return applicable == (operation == EAuthorityCase::Applicable) ? 1 : 0;
        }
        case EAuthorityCase::CheckGrant:
            return authority::CheckAuthority(context.Operation, context.Requirement, context.One)
                       ? 1
                       : 0;
        case EAuthorityCase::PreflightOne:
            return context.Effects.CheckAuthority(context.One) ? 1 : 0;
        case EAuthorityCase::PreflightMany:
            return context.Effects.CheckAuthority(context.Many) ? 1 : 0;
        case EAuthorityCase::NativeRead:
            if (!CheckAuthorityTarget(context.NativeTarget))
            {
                return 0;
            }

            ++work.Calls;

            return ExecuteAuthorityTarget(context.NativeTarget, work.Request, work.Response) &&
                           work.Response == expected && work.Calls == 1
                       ? work.Response
                       : 0;
        case EAuthorityCase::NativeDenied:
        {
            const SAuthorityTarget invalid{0};
            const auto checked = CheckAuthorityTarget(invalid);

            return !checked && checked.error() == std::errc::permission_denied &&
                           work.Response == 0 && work.Calls == 0
                       ? 1
                       : 0;
        }
        case EAuthorityCase::InvokeOne:
        case EAuthorityCase::InvokeMany:
        {
            const auto scope = operation == EAuthorityCase::InvokeOne ? context.One : context.Many;
            const auto result =
                invocation::InvokeProtected(context.Binding, context.Endpoint, {}, scope, policy);

            return result && result->Arguments().empty() && work.Response == expected &&
                           work.Calls == 1
                       ? work.Response
                       : 0;
        }
        case EAuthorityCase::InvokeMissing:
        case EAuthorityCase::InvokeWrong:
        {
            const auto scope = operation == EAuthorityCase::InvokeMissing
                                   ? authority::AuthorityScopeView{}
                                   : context.Wrong;

            const auto result =
                invocation::InvokeProtected(context.Binding, context.Endpoint, {}, scope, policy);

            return !result && result.error().Phase == invocation::EInvocationPhase::Admission &&
                           result.error().Error == std::errc::permission_denied &&
                           !result.error().BehaviorCalled() && work.Response == 0 && work.Calls == 0
                       ? 1
                       : 0;
        }
        }

        return 0;
    }
} // namespace ue::benchmarks
