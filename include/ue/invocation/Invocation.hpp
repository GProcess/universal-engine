#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <expected>
#include <system_error>
#include <utility>

namespace ue::invocation
{
    enum class EInvocationPhase
    {
        Admission,
        MandatoryProperties,
        BeforeExecution,
        Execution,
        OutputConstruction,
        AfterExecution
    };

    // Returned failures identify whether the business operation was entered.
    // They do not describe external effects or rollback.
    struct SInvocationFailure
    {
        EInvocationPhase Phase;
        std::error_code Error;

        [[nodiscard]] bool BehaviorCalled() const noexcept
        {
            return Phase == EInvocationPhase::Execution ||
                   Phase == EInvocationPhase::OutputConstruction ||
                   Phase == EInvocationPhase::AfterExecution;
        }
    };

    using InvocationResult = std::expected<InvocationOutputs, SInvocationFailure>;

    using InvocationPropertyAssessmentOperation = TResult<contract::SPropertyAssessment> (*)(
        const InvocationEndpoint&, const contract::ContractDescriptor&,
        const contract::ContractProperty&, contract::ArgumentSequenceView);

    struct SInvocationPolicy
    {
        InvocationAdmissionOperation Admit = nullptr;
        InvocationPropertyAssessmentOperation AssessProperty = nullptr;
        contract::SArgumentValidationPolicy Arguments = {};
    };

    namespace detail
    {
        [[nodiscard]] inline std::unexpected<SInvocationFailure>
        InvocationFailure(EInvocationPhase phase, std::error_code error) noexcept
        {
            if (!error)
            {
                error = make_error_code(EErrorCode::InvalidState);
            }

            return std::unexpected(SInvocationFailure{phase, error});
        }
    } // namespace detail

    // Synchronous trusted-native invocation. All borrowed definitions and inputs
    // must remain alive, stable and externally synchronized throughout the call.
    // Callback exceptions propagate; only validated outputs are published.
    [[nodiscard]] inline InvocationResult Invoke(const contributions::ContributionBinding& binding,
                                                 const InvocationEndpoint& endpoint,
                                                 contract::ArgumentSequenceView inputs,
                                                 SInvocationPolicy policy = {})
    {
        const auto admitted =
            CheckInvocationAdmission(binding, endpoint, inputs, policy.Admit, policy.Arguments);

        if (!admitted)
        {
            return detail::InvocationFailure(EInvocationPhase::Admission, admitted.error());
        }

        const auto requested = binding.RequestedContract();
        const auto* declarations = requested.Declarations();

        // Successful admission requires complete declarations and exact associations.
        const auto satisfied = declarations->AssessMandatoryProperties(
            [&endpoint, inputs,
             assess = policy.AssessProperty](const contract::ContractDescriptor& descriptor,
                                             const contract::ContractProperty& property)
                -> TResult<contract::SPropertyAssessment>
            {
                if (assess == nullptr)
                {
                    return contract::SPropertyAssessment{};
                }

                return assess(endpoint, descriptor, property, inputs);
            });

        if (!satisfied)
        {
            return detail::InvocationFailure(EInvocationPhase::MandatoryProperties,
                                             satisfied.error());
        }

        if (!*satisfied)
        {
            return detail::InvocationFailure(
                EInvocationPhase::MandatoryProperties,
                std::make_error_code(std::errc::operation_not_supported));
        }

        const auto before = requested.ValidateBefore(inputs, policy.Arguments);

        if (!before)
        {
            return detail::InvocationFailure(EInvocationPhase::BeforeExecution, before.error());
        }

        InvocationOutputBuilder builder{requested.Signature(), policy.Arguments};

        const auto executed = endpoint.Operation()(endpoint.State(), inputs, builder.Writer());

        if (!executed)
        {
            return detail::InvocationFailure(EInvocationPhase::Execution, executed.error());
        }

        auto outputs = builder.Finish();

        if (!outputs)
        {
            return detail::InvocationFailure(EInvocationPhase::OutputConstruction, outputs.error());
        }

        const auto after = requested.ValidateAfter(inputs, outputs->Arguments(), policy.Arguments);

        if (!after)
        {
            return detail::InvocationFailure(EInvocationPhase::AfterExecution, after.error());
        }

        return std::move(*outputs);
    }
} // namespace ue::invocation
