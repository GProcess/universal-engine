#include "InvocationBenchmarkOperations.hpp"

#include <ue/contract/ContractDeclarations.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <array>
#include <expected>
#include <string_view>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    namespace
    {
        using invocation::EInvocationPhase;
        using invocation::InvocationEndpoint;
        using invocation::InvocationOutputWriter;
        using invocation::InvocationResult;

        int Advance(int input) noexcept
        {
            return input + 1;
        }

        const int* ReadInput(contract::ArgumentSequenceView inputs) noexcept
        {
            if (inputs.size() != 1 || inputs.front().Name != "value")
            {
                return nullptr;
            }

            return inputs.front().Value.NativeView().TryGet<int>();
        }

        TResult<information::SemanticValue>
        MakePayload(const information::NativeRepresentation& representation, int value)
        {
            return information::SemanticValue::Bind(representation,
                                                    information::Value::Make<int>(value));
        }

        TResult<void> WriteValue(information::ValueView state,
                                 contract::ArgumentSequenceView inputs,
                                 InvocationOutputWriter& writer, std::string_view name)
        {
            const auto* representation = state.TryGet<information::NativeRepresentation>();
            const auto* input = ReadInput(inputs);

            if (representation == nullptr || input == nullptr || *input < 0 || *input > 2048)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            auto value = MakePayload(*representation, Advance(*input));

            if (!value)
            {
                return std::unexpected(value.error());
            }

            return writer.Add(name, std::move(*value));
        }

        TResult<void> Allow(const contributions::ContributionBinding& binding,
                            const InvocationEndpoint& endpoint,
                            contract::ArgumentSequenceView inputs,
                            contract::SArgumentValidationPolicy)
        {
            if (endpoint.State().TryGet<information::NativeRepresentation>() == nullptr ||
                &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor() ||
                ReadInput(inputs) == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }

        TResult<void> Deny(const contributions::ContributionBinding&, const InvocationEndpoint&,
                           contract::ArgumentSequenceView, contract::SArgumentValidationPolicy)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        TResult<contract::SPropertyAssessment>
        AssessInvocationSupport(const InvocationEndpoint& endpoint,
                                const contract::ContractDescriptor&,
                                const contract::ContractProperty&, contract::ArgumentSequenceView)
        {
            return contract::SPropertyAssessment{
                .Supported =
                    endpoint.State().TryGet<information::NativeRepresentation>() != nullptr};
        }

        constexpr invocation::SInvocationPolicy Policy{.Admit = Allow,
                                                       .AssessProperty = AssessInvocationSupport};

        std::uint64_t ReadPayload(information::SemanticValueView view) noexcept
        {
            const auto* value = view.NativeView().TryGet<int>();

            return value != nullptr && *value > 0 ? static_cast<std::uint64_t>(*value) : 0;
        }

        std::uint64_t ReadOutputs(const invocation::InvocationOutputs& outputs) noexcept
        {
            const auto* value = outputs.Find("value");

            return outputs.Arguments().size() == 1 && value != nullptr ? ReadPayload(value->Value)
                                                                       : 0;
        }

        std::uint64_t ReadResult(const InvocationResult& result) noexcept
        {
            return result ? ReadOutputs(*result) : 0;
        }

        bool HasFailure(const InvocationResult& result, EInvocationPhase phase,
                        std::errc error) noexcept
        {
            return !result && result.error().Phase == phase &&
                   result.error().Error == std::make_error_code(error);
        }
    } // namespace

    TResult<void> ExecuteValue(information::ValueView state, contract::ArgumentSequenceView inputs,
                               InvocationOutputWriter& writer)
    {
        return WriteValue(state, inputs, writer, "value");
    }

    TResult<void> ExecuteNoOutput(information::ValueView state,
                                  contract::ArgumentSequenceView inputs, InvocationOutputWriter&)
    {
        const auto* value = ReadInput(inputs);

        if (state.TryGet<information::NativeRepresentation>() == nullptr || value == nullptr ||
            *value < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        return {};
    }

    TResult<void> ExecuteInvalidOutput(information::ValueView state,
                                       contract::ArgumentSequenceView inputs,
                                       InvocationOutputWriter& writer)
    {
        const auto rejected = WriteValue(state, inputs, writer, "unknown");

        if (rejected || rejected.error() != std::make_error_code(std::errc::invalid_argument))
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        return {};
    }

    TResult<contract::SPropertyAssessment>
    AssessResolutionSupport(const contributions::SContributionRegistration&,
                            const contract::ContractDescriptor&, const contract::ContractProperty&)
    {
        return contract::SPropertyAssessment{.Supported = true};
    }

    std::uint64_t RunInvocationCase(EInvocationCase operation,
                                    const SInvocationBenchmarkContext& context,
                                    std::size_t iteration)
    {
        using enum EInvocationCase;
        using invocation::FindInvocationEndpoint;
        using invocation::Invoke;

        const int input = static_cast<int>(iteration % 1024);

        switch (operation)
        {
        case DirectScalar:
            return static_cast<std::uint64_t>(Advance(input));
        case DirectPayload:
        {
            const auto value = MakePayload(context.Representation, Advance(input));

            return value ? ReadPayload(value->AsReadOnly()) : 0;
        }
        case CheckEndpoint:
            return context.Endpoint.CheckBinding(context.Binding) ? 1 : 0;
        case LookupHit:
        {
            const auto found = FindInvocationEndpoint(context.Binding, context.Endpoints);

            return found && &found->Contribution().Descriptor() ==
                                &context.Endpoint.Contribution().Descriptor()
                       ? 1
                       : 0;
        }
        case LookupMiss:
        {
            const auto found = FindInvocationEndpoint(context.MissingBinding, context.Endpoints);

            return !found && found.error() == make_error_code(EErrorCode::NotFound) ? 1 : 0;
        }
        case LookupAmbiguous:
        {
            const auto found = FindInvocationEndpoint(context.Binding, context.DuplicateEndpoints);

            return !found && found.error() == make_error_code(EErrorCode::Ambiguous) ? 1 : 0;
        }
        default:
            break;
        }

        const auto value = information::SemanticValueView::Bind(
            context.Representation, information::ValueView::Borrow(input));

        if (!value)
        {
            return 0;
        }

        const std::array inputs{contract::SNamedArgument{"value", *value}};

        switch (operation)
        {
        case DirectOwned:
        {
            invocation::InvocationOutputBuilder builder{
                context.Binding.RequestedContract().Signature()};

            if (!context.Endpoint.Operation()(context.Endpoint.State(), inputs, builder.Writer()))
            {
                return 0;
            }

            const auto outputs = builder.Finish();

            return outputs ? ReadOutputs(*outputs) : 0;
        }
        case Admit:
            return invocation::CheckInvocationAdmission(context.Binding, context.Endpoint, inputs,
                                                        Policy.Admit)
                       ? 1
                       : 0;
        case RefuseAdmission:
        {
            const auto refused = invocation::CheckInvocationAdmission(
                context.Binding, context.Endpoint, inputs, Deny);

            return !refused && refused.error() == std::make_error_code(std::errc::permission_denied)
                       ? 1
                       : 0;
        }
        case InvokeNoOutput:
        {
            const auto result =
                Invoke(context.NoOutputBinding, context.NoOutputEndpoint, inputs, Policy);

            return result && result->Arguments().empty() ? 1 : 0;
        }
        case InvokeDenied:
            return HasFailure(Invoke(context.Binding, context.Endpoint, inputs, {.Admit = Deny}),
                              EInvocationPhase::Admission, std::errc::permission_denied)
                       ? 1
                       : 0;
        case InvokeUnassessed:
            return HasFailure(
                       Invoke(context.Binding, context.Endpoint, inputs, {.Admit = Policy.Admit}),
                       EInvocationPhase::MandatoryProperties, std::errc::operation_not_supported)
                       ? 1
                       : 0;
        case InvokeOwned:
            return ReadResult(Invoke(context.Binding, context.Endpoint, inputs, Policy));
        case InvokeInvalidOutput:
            return HasFailure(
                       Invoke(context.Binding, context.InvalidOutputEndpoint, inputs, Policy),
                       EInvocationPhase::OutputConstruction, std::errc::invalid_argument)
                       ? 1
                       : 0;
        case Compose:
        {
            const auto first = Invoke(context.Binding, context.Endpoint, inputs, Policy);

            return first ? ReadResult(Invoke(context.Binding, context.Endpoint, first->Arguments(),
                                             Policy))
                         : 0;
        }
        case ResolvedInvoke:
        {
            const auto& descriptor = context.Binding.Contribution().Descriptor();
            const auto selected = contributions::ResolveExplicit(
                context.Registrations, descriptor.Id(), descriptor.Version(), context.Requirements);

            if (!selected)
            {
                return 0;
            }

            const auto binding = contributions::ContributionBinding::Create(
                context.Requirements.Contract, selected->Contribution);

            if (!binding)
            {
                return 0;
            }

            const auto endpoint = FindInvocationEndpoint(*binding, context.Endpoints);

            return endpoint ? ReadResult(Invoke(*binding, *endpoint, inputs, Policy)) : 0;
        }
        default:
            return 0;
        }
    }
} // namespace ue::benchmarks
