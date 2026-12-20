#include "DynamicFoundationBenchmarkOperations.hpp"

#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <array>
#include <expected>
#include <functional>
#include <string_view>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    namespace
    {
        namespace contracts = ue::contract;
        namespace contributions = ue::contributions;
        namespace information = ue::information;
        namespace invocation = ue::invocation;

        constexpr information::SConversionPolicy ConversionPolicy{.RequireReversible = true,
                                                                  .RequireSourceValidation = true,
                                                                  .RequireTargetValidation = true};

        constexpr contracts::SArgumentValidationPolicy ArgumentPolicy{.RequireContentValidation =
                                                                          true};

        TResult<void> ValidateUnits(const SFoundationUnits& value)
        {
            if (value.Count < 0 || value.Count > 2048)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return {};
        }

        TResult<void> ValidatePairs(const SFoundationPairs& value)
        {
            if (value.Count < 0 || value.Count > 1024)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return {};
        }

        TResult<information::Value> ConvertUnits(const SFoundationUnits& value)
        {
            if (value.Count % 2 != 0)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return information::Value::Make<SFoundationPairs>(SFoundationPairs{value.Count / 2});
        }

        information::RepresentationDescriptor MakeDescriptor(std::string_view name)
        {
            const auto semantic =
                information::SemanticTypeDescriptor::Create(
                    information::SemanticTypeId::Parse("benchmark.foundation.quantity").value(),
                    {1, 0, 0})
                    .value();

            return information::RepresentationDescriptor::Create(
                       information::RepresentationId::Parse(name).value(), {1, 0, 0}, semantic)
                .value();
        }

        TResult<void> CheckTarget(const SFoundationTarget& target)
        {
            if (target.Increment != 1)
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }

        TResult<void> Advance(SFoundationTarget& target, const SFoundationPairs& input,
                              SFoundationPairs& output)
        {
            if (input.Count < 0 || input.Count >= 1024)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            output.Count = input.Count + target.Increment;

            return {};
        }

        const SFoundationPairs* ReadInput(contracts::ArgumentSequenceView inputs)
        {
            if (inputs.size() != 1 || inputs.front().Name != "pairs")
            {
                return nullptr;
            }

            return inputs.front().Value.NativeView().TryGet<SFoundationPairs>();
        }

        TResult<void> WriteOutput(const SFoundationState& state, SFoundationPairs output,
                                  invocation::InvocationOutputWriter& writer)
        {
            auto value = information::SemanticValue::Bind(
                *state.Representation, information::Value::Make<SFoundationPairs>(output));

            if (!value)
            {
                return std::unexpected(value.error());
            }

            return writer.Add("pairs", std::move(*value));
        }

        TResult<void> Admit(const contributions::ContributionBinding& binding,
                            const invocation::InvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView, contracts::SArgumentValidationPolicy)
        {
            if (endpoint.State().TryGet<SFoundationState>() == nullptr ||
                &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor())
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }

        TResult<void> AdmitProtected(const contributions::ContributionBinding& binding,
                                     const invocation::ProtectedInvocationEndpoint& endpoint,
                                     contracts::ArgumentSequenceView, authority::AuthorityScopeView,
                                     contracts::SArgumentValidationPolicy)
        {
            if (endpoint.State().TryGet<SFoundationState>() == nullptr ||
                &binding.Contribution().Descriptor() !=
                    &endpoint.Effects().Contribution().Descriptor())
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }

        constexpr invocation::SInvocationPolicy Policy{.Admit = Admit, .Arguments = ArgumentPolicy};

        constexpr invocation::SProtectedInvocationPolicy ProtectedPolicy{
            .Admit = AdmitProtected, .Arguments = ArgumentPolicy};

        std::uint64_t ReadOutput(const invocation::InvocationOutputs& outputs,
                                 const information::NativeRepresentation& representation)
        {
            const auto* argument = outputs.Find("pairs");

            if (outputs.Arguments().size() != 1 || argument == nullptr ||
                argument->Value.Association() != &representation)
            {
                return 0;
            }

            const auto* value = argument->Value.NativeView().TryGet<SFoundationPairs>();

            return value != nullptr && value->Count > 0 ? static_cast<std::uint64_t>(value->Count)
                                                        : 0;
        }

        std::uint64_t NativeOwned(const SFoundationContext& context,
                                  contracts::ArgumentSequenceView arguments)
        {
            const auto* input = ReadInput(arguments);

            if (input == nullptr || !ValidatePairs(*input))
            {
                return 0;
            }

            invocation::InvocationOutputBuilder builder{
                context.Binding.RequestedContract().Signature(), ArgumentPolicy};

            if (!ExecuteFoundation(context.Endpoint.State(), arguments, builder.Writer()))
            {
                return 0;
            }

            const auto outputs = builder.Finish();

            if (!outputs)
            {
                return 0;
            }

            const auto* output = ReadInput(outputs->Arguments());

            return output != nullptr && ValidatePairs(*output)
                       ? ReadOutput(*outputs, context.Target)
                       : 0;
        }

        std::uint64_t RunBound(EFoundationCase operation, const SFoundationContext& context,
                               information::SemanticValueView input)
        {
            const std::array arguments{contracts::SNamedArgument{"pairs", input}};

            if (operation == EFoundationCase::NativeOwned ||
                operation == EFoundationCase::NativeAdapted)
            {
                return NativeOwned(context, arguments);
            }

            const auto result =
                operation == EFoundationCase::ProtectedBound ||
                        operation == EFoundationCase::ProtectedAdapted
                    ? invocation::InvokeProtected(context.ProtectedBinding,
                                                  context.ProtectedEndpoint, arguments,
                                                  context.Scope, ProtectedPolicy)
                    : invocation::Invoke(context.Binding, context.Endpoint, arguments, Policy);

            return result ? ReadOutput(*result, context.Target) : 0;
        }

        std::uint64_t MetadataSetup()
        {
            const auto source = MakeFoundationSource();
            const auto target = MakeFoundationTarget();

            const auto conversion = MakeFoundationConversion(source, target);

            const auto requirement = contracts::InformationRequirement::Create(
                                         "pairs", target, contracts::EInformationPresence::Required)
                                         .value();

            const auto signature =
                contracts::ContractSignature::Create(
                    contracts::ContractDescriptor::Create(
                        information::ContractId::Parse("benchmark.foundation.setup").value(),
                        {1, 0, 0})
                        .value(),
                    {requirement}, {requirement})
                    .value();

            const auto contract = contracts::ContractView::Create(signature).value();

            const auto descriptor =
                contributions::ContributionDescriptor::Create(
                    information::ContributionId::Parse("benchmark.foundation.setup.native").value(),
                    {1, 0, 0}, information::ContributionKindId::Parse("benchmark.behavior").value())
                    .value();

            const auto contribution =
                contributions::ContributionView::Create(descriptor, contract).value();

            return conversion.HasValue() && contribution.CheckAssociations() &&
                           signature.Inputs().size() == 1 && signature.Outputs().size() == 1
                       ? 1
                       : 0;
        }
    } // namespace

    information::NativeRepresentation MakeFoundationSource()
    {
        return information::NativeRepresentation::CreateValidated<SFoundationUnits, ValidateUnits>(
                   MakeDescriptor("benchmark.foundation.units"))
            .value();
    }

    information::NativeRepresentation MakeFoundationTarget()
    {
        return information::NativeRepresentation::CreateValidated<SFoundationPairs, ValidatePairs>(
                   MakeDescriptor("benchmark.foundation.pairs"))
            .value();
    }

    information::NativeConversion
    MakeFoundationConversion(const information::NativeRepresentation& source,
                             const information::NativeRepresentation& target)
    {
        return information::NativeConversion::Create<SFoundationUnits, SFoundationPairs,
                                                     ConvertUnits>(
                   information::ConversionDescriptor::Create(
                       information::ConversionId::Parse("benchmark.foundation.convert").value(),
                       {1, 0, 0}, source, target,
                       {information::EConversionPreservation::Lossless,
                        information::EConversionReversibility::Reversible})
                       .value())
            .value();
    }

    TResult<authority::ProtectedOperation>
    MakeFoundationOperation(const contract::ContractDeclarations& declarations,
                            const contract::ContractProperty& effect)
    {
        return authority::ProtectedOperation::Create<SFoundationTarget, SFoundationPairs,
                                                     SFoundationPairs, CheckTarget, Advance>(
            declarations, effect, information::Value::Make<SFoundationTarget>());
    }

    TResult<void> ExecuteFoundation(information::ValueView state,
                                    contract::ArgumentSequenceView inputs,
                                    invocation::InvocationOutputWriter& writer)
    {
        const auto* context = state.TryGet<SFoundationState>();
        const auto* input = ReadInput(inputs);

        if (context == nullptr || context->Representation == nullptr || input == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        SFoundationTarget target;
        SFoundationPairs output{};

        if (const auto advanced = Advance(target, *input, output); !advanced)
        {
            return advanced;
        }

        return WriteOutput(*context, output, writer);
    }

    TResult<void> ExecuteProtectedFoundation(information::ValueView state,
                                             contract::ArgumentSequenceView inputs,
                                             invocation::ProtectedEffectAccess& access,
                                             invocation::InvocationOutputWriter& writer)
    {
        const auto* context = state.TryGet<SFoundationState>();
        const auto* input = ReadInput(inputs);

        if (context == nullptr || context->Representation == nullptr ||
            context->Operation == nullptr || input == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        SFoundationPairs output{};

        if (const auto advanced =
                access.Perform(*context->Operation, information::ValueView::Borrow(*input),
                               information::MutableValueView::Borrow(output));
            !advanced)
        {
            return advanced;
        }

        return WriteOutput(*context, output, writer);
    }

    std::uint64_t RunFoundationCase(EFoundationCase operation, const SFoundationContext& context,
                                    std::size_t iteration)
    {
        using enum EFoundationCase;

        if (operation == Metadata)
        {
            return MetadataSetup();
        }

        const auto& descriptor = context.Binding.Contribution().Descriptor();

        const auto contract = context.Binding.RequestedContract();

        if (operation == RegisterDiscover)
        {
            contributions::ContributionCatalog catalog;

            if (!catalog.Register(context.Binding.Contribution(),
                                  contributions::EContributionAvailability::Available))
            {
                return 0;
            }

            const auto found = catalog.Discover(
                {.ContractIdentity = std::cref(contract.Signature().Descriptor().Id()),
                 .Availability = contributions::EContributionAvailability::Available});

            return found && found->size() == 1 &&
                           &found->front().Contribution.Descriptor() == &descriptor
                       ? 1
                       : 0;
        }

        if (operation == ResolveBind)
        {
            const auto resolved = contributions::ResolveExplicit(
                context.Catalog.Entries(), descriptor.Id(), descriptor.Version(), {contract});

            if (!resolved)
            {
                return 0;
            }

            const auto binding =
                contributions::ContributionBinding::Create(contract, resolved->Contribution);

            const std::array endpoints{context.Endpoint};

            if (!binding)
            {
                return 0;
            }

            const auto endpoint = invocation::FindInvocationEndpoint(*binding, endpoints);

            return endpoint && &endpoint->Contribution().Descriptor() == &descriptor ? 1 : 0;
        }

        const int count = static_cast<int>(iteration % 1024);
        const SFoundationPairs pairs{count};

        if (operation == NativeScalar)
        {
            SFoundationTarget target;
            SFoundationPairs output{};

            return ValidatePairs(pairs) && Advance(target, pairs, output) && ValidatePairs(output)
                       ? static_cast<std::uint64_t>(output.Count)
                       : 0;
        }

        const SFoundationUnits units{count * 2};

        if (operation == NativeAdapted)
        {
            if (!ValidateUnits(units))
            {
                return 0;
            }

            auto converted = ConvertUnits(units);

            if (!converted)
            {
                return 0;
            }

            auto adapted = information::SemanticValue::Bind(context.Target, std::move(*converted));

            if (!adapted || !context.Target.Validate(adapted->AsReadOnly().NativeView()))
            {
                return 0;
            }

            return RunBound(operation, context, adapted->AsReadOnly());
        }

        if (operation == DynamicAdapted || operation == ProtectedAdapted)
        {
            const auto raw = information::SemanticValueView::Bind(
                context.Source, information::ValueView::Borrow(units));

            if (!raw)
            {
                return 0;
            }

            const std::array path{std::cref(context.Conversion)};

            const auto adapted =
                information::ConvertChain(*raw, context.Target, path, ConversionPolicy);

            return adapted ? RunBound(operation, context, adapted->AsReadOnly()) : 0;
        }

        const auto input = information::SemanticValueView::Bind(
            context.Target, information::ValueView::Borrow(pairs));

        return input ? RunBound(operation, context, *input) : 0;
    }
} // namespace ue::benchmarks
