#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

namespace ue::benchmarks
{
    enum class EInvocationCase
    {
        DirectScalar,
        DirectPayload,
        DirectOwned,
        CheckEndpoint,
        Admit,
        RefuseAdmission,
        InvokeNoOutput,
        InvokeDenied,
        InvokeUnassessed,
        InvokeOwned,
        InvokeInvalidOutput,
        Compose,
        LookupHit,
        LookupMiss,
        LookupAmbiguous,
        ResolvedInvoke
    };

    struct SInvocationBenchmarkContext
    {
        const information::NativeRepresentation& Representation;
        const contributions::ContributionBinding& Binding;
        const contributions::ContributionBinding& MissingBinding;
        const contributions::ContributionBinding& NoOutputBinding;
        const invocation::InvocationEndpoint& Endpoint;
        const invocation::InvocationEndpoint& NoOutputEndpoint;
        const invocation::InvocationEndpoint& InvalidOutputEndpoint;
        std::span<const invocation::InvocationEndpoint> Endpoints;
        std::span<const invocation::InvocationEndpoint> DuplicateEndpoints;
        std::span<const contributions::SContributionRegistration> Registrations;
        contributions::SResolutionRequirements Requirements;
    };

    [[nodiscard]] TResult<void> ExecuteValue(information::ValueView state,
                                             contract::ArgumentSequenceView inputs,
                                             invocation::InvocationOutputWriter& writer);

    [[nodiscard]] TResult<void> ExecuteNoOutput(information::ValueView state,
                                                contract::ArgumentSequenceView inputs,
                                                invocation::InvocationOutputWriter& writer);

    [[nodiscard]] TResult<void> ExecuteInvalidOutput(information::ValueView state,
                                                     contract::ArgumentSequenceView inputs,
                                                     invocation::InvocationOutputWriter& writer);

    [[nodiscard]] TResult<contract::SPropertyAssessment>
    AssessResolutionSupport(const contributions::SContributionRegistration& candidate,
                            const contract::ContractDescriptor& descriptor,
                            const contract::ContractProperty& property);

    // Returns a positive result token; zero indicates an unexpected outcome.
    [[nodiscard]] std::uint64_t RunInvocationCase(EInvocationCase operation,
                                                  const SInvocationBenchmarkContext& context,
                                                  std::size_t iteration);
} // namespace ue::benchmarks
