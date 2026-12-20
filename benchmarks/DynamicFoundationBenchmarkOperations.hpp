#pragma once

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <cstddef>
#include <cstdint>

namespace ue::benchmarks
{
    enum class EFoundationCase
    {
        Metadata,
        RegisterDiscover,
        ResolveBind,
        NativeScalar,
        NativeOwned,
        NativeAdapted,
        DynamicBound,
        DynamicAdapted,
        ProtectedBound,
        ProtectedAdapted
    };

    struct SFoundationUnits
    {
        int Count;
    };

    struct SFoundationPairs
    {
        int Count;
    };

    struct SFoundationTarget
    {
        int Increment = 1;
    };

    struct SFoundationState
    {
        const information::NativeRepresentation* Representation;
        const authority::ProtectedOperation* Operation = nullptr;
    };

    struct SFoundationContext
    {
        const information::NativeRepresentation& Source;
        const information::NativeRepresentation& Target;
        const information::NativeConversion& Conversion;
        const contributions::ContributionCatalog& Catalog;
        const contributions::ContributionBinding& Binding;
        const invocation::InvocationEndpoint& Endpoint;
        const contributions::ContributionBinding& ProtectedBinding;
        const invocation::ProtectedInvocationEndpoint& ProtectedEndpoint;
        authority::AuthorityScopeView Scope;
    };

    [[nodiscard]] information::NativeRepresentation MakeFoundationSource();

    [[nodiscard]] information::NativeRepresentation MakeFoundationTarget();

    [[nodiscard]] information::NativeConversion
    MakeFoundationConversion(const information::NativeRepresentation& source,
                             const information::NativeRepresentation& target);

    [[nodiscard]] TResult<authority::ProtectedOperation>
    MakeFoundationOperation(const contract::ContractDeclarations& declarations,
                            const contract::ContractProperty& effect);

    [[nodiscard]] TResult<void> ExecuteFoundation(information::ValueView state,
                                                  contract::ArgumentSequenceView inputs,
                                                  invocation::InvocationOutputWriter& writer);

    [[nodiscard]] TResult<void>
    ExecuteProtectedFoundation(information::ValueView state, contract::ArgumentSequenceView inputs,
                               invocation::ProtectedEffectAccess& access,
                               invocation::InvocationOutputWriter& writer);

    [[nodiscard]] std::uint64_t RunFoundationCase(EFoundationCase operation,
                                                  const SFoundationContext& context,
                                                  std::size_t iteration);
} // namespace ue::benchmarks
