#pragma once

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <cstddef>
#include <cstdint>

namespace ue::benchmarks
{
    enum class EAuthorityCase
    {
        NativeOwner,
        ProtectedOwner,
        IssueGrant,
        CheckGrant,
        PreflightOne,
        PreflightMany,
        NativeRead,
        NativeDenied,
        InvokeOne,
        InvokeMany,
        InvokeMissing,
        InvokeWrong,
        ControlledIssue,
        DelegateGrant,
        IssueAndRevoke,
        RevokeGrant,
        Applicable,
        Inapplicable
    };

    struct SAuthorityTarget
    {
        std::uint64_t Increment = 1;
    };

    struct SAuthorityWork
    {
        const authority::ProtectedOperation* Operation;
        std::uint64_t Request = 0;
        std::uint64_t Response = 0;
        unsigned int Calls = 0;
    };

    struct SAuthorityBenchmarkContext
    {
        const contract::ContractDeclarations& Declarations;
        const contract::ContractProperty& Effect;
        const contract::ContractProperty& Requirement;
        const authority::ProtectedOperation& Operation;
        const authority::EffectBindings& Effects;
        const contributions::ContributionBinding& Binding;
        const invocation::ProtectedInvocationEndpoint& Endpoint;
        authority::AuthorityScopeView One;
        authority::AuthorityScopeView Many;
        authority::AuthorityScopeView Wrong;
        SAuthorityTarget& NativeTarget;
        SAuthorityWork& Work;
        authority::AuthorityRevoker* Revoker = nullptr;
    };

    [[nodiscard]] TResult<void> CheckAuthorityTarget(const SAuthorityTarget& target);

    [[nodiscard]] TResult<void> ExecuteAuthorityTarget(SAuthorityTarget& target,
                                                       const std::uint64_t& request,
                                                       std::uint64_t& response);

    [[nodiscard]] TResult<authority::ProtectedOperation>
    MakeAuthorityOperation(const contract::ContractDeclarations& declarations,
                           const contract::ContractProperty& effect);

    [[nodiscard]] TResult<void> ExecuteProtectedScalar(information::ValueView state,
                                                       contract::ArgumentSequenceView inputs,
                                                       invocation::ProtectedEffectAccess& access,
                                                       invocation::InvocationOutputWriter& writer);

    [[nodiscard]] TResult<void>
    AdmitAuthorityInvocation(const contributions::ContributionBinding& binding,
                             const invocation::ProtectedInvocationEndpoint& endpoint,
                             contract::ArgumentSequenceView inputs,
                             authority::AuthorityScopeView scope,
                             contract::SArgumentValidationPolicy policy);

    [[nodiscard]] std::uint64_t RunAuthorityCase(EAuthorityCase operation,
                                                 const SAuthorityBenchmarkContext& context,
                                                 std::size_t iteration);
} // namespace ue::benchmarks
