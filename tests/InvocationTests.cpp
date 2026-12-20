#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

namespace
{
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using contributions::ContributionBinding;
    using invocation::EInvocationPhase;
    using invocation::InvocationEndpoint;
    using invocation::InvocationResult;
    using invocation::Invoke;
    using invocation::SInvocationPolicy;

    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

    enum class EEvent
    {
        None,
        Admission,
        Assessment,
        InputContent,
        Before,
        Execution,
        OutputContent,
        After
    };

    enum class EFailureMode
    {
        None,
        Error,
        Zero,
        Exception
    };

    enum class EOutputMode
    {
        Normal,
        Missing,
        Unknown,
        Duplicate,
        Incorrect
    };

    constexpr std::array ExpectedTrace{
        EEvent::Admission, EEvent::Assessment,   EEvent::InputContent,  EEvent::Before,
        EEvent::Execution, EEvent::InputContent, EEvent::OutputContent, EEvent::After};

    struct SProbe
    {
        mutable std::vector<EEvent> Events;
        mutable unsigned int Destroyed = 0;
        EEvent FailureAt = EEvent::None;
        EFailureMode FailureMode = EFailureMode::None;
        EOutputMode OutputMode = EOutputMode::Normal;
        bool Evidence = true;
        bool RejectRevalidation = false;
        const information::NativeRepresentation* OutputRepresentation = nullptr;
    };

    struct SInput
    {
        const SProbe* Probe;
        int Value;
    };

    struct SOutput
    {
        SOutput(const SProbe& probe, int value) noexcept : Probe(&probe), Value(value)
        {
        }

        SOutput(const SOutput&) = delete;
        SOutput(SOutput&&) = delete;
        SOutput& operator=(const SOutput&) = delete;
        SOutput& operator=(SOutput&&) = delete;

        ~SOutput()
        {
            ++Probe->Destroyed;
        }

        const SProbe* Probe;
        int Value;
    };

    static_assert(!std::is_copy_constructible_v<InvocationResult>);
    static_assert(std::is_move_constructible_v<InvocationResult>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool HasFailure(const InvocationResult& result, EInvocationPhase phase, std::error_code error,
                    bool behaviorCalled)
    {
        return !result && result.error().Phase == phase && result.error().Error == error &&
               result.error().BehaviorCalled() == behaviorCalled;
    }

    bool HasTrace(const SProbe& probe, std::size_t count)
    {
        return std::ranges::equal(probe.Events, std::span{ExpectedTrace}.first(count));
    }

    ue::TResult<void> FailAt(const SProbe& probe, EEvent event)
    {
        if (probe.FailureAt == event)
        {
            switch (probe.FailureMode)
            {
            case EFailureMode::None:
                break;
            case EFailureMode::Error:
                return std::unexpected(std::make_error_code(std::errc::io_error));
            case EFailureMode::Zero:
                return std::unexpected(std::error_code{});
            case EFailureMode::Exception:
                throw std::runtime_error("Invocation callback failure");
            }
        }

        return {};
    }

    ue::TResult<void> Record(const SProbe& probe, EEvent event)
    {
        probe.Events.push_back(event);

        return FailAt(probe, event);
    }

    const SInput* ReadInput(contracts::ArgumentSequenceView inputs) noexcept
    {
        if (inputs.size() != 1 || inputs.front().Name != "input")
        {
            return nullptr;
        }

        return inputs.front().Value.NativeView().TryGet<SInput>();
    }

    ue::TResult<void> ValidateInput(const SInput& input)
    {
        if (input.Probe->RejectRevalidation &&
            std::ranges::find(input.Probe->Events, EEvent::Execution) != input.Probe->Events.end())
        {
            input.Probe->Events.push_back(EEvent::InputContent);

            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return Record(*input.Probe, EEvent::InputContent);
    }

    ue::TResult<void> ValidateOutput(const SOutput& output)
    {
        return Record(*output.Probe, EEvent::OutputContent);
    }

    ue::TResult<void> CheckBefore(const contracts::SConditionContext& context)
    {
        const auto* input = ReadInput(context.Inputs);

        if (input == nullptr || context.Stage != contracts::EConditionStage::Before ||
            !context.Outputs.empty())
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        return Record(*input->Probe, EEvent::Before);
    }

    ue::TResult<void> CheckAfter(const contracts::SConditionContext& context)
    {
        const auto* input = ReadInput(context.Inputs);
        const auto* argument = context.FindOutput("output");

        if (input == nullptr || argument == nullptr ||
            context.Stage != contracts::EConditionStage::After)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto* output = argument->Value.NativeView().TryGet<SOutput>();

        if (output == nullptr || output->Probe != input->Probe)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (const auto recorded = Record(*input->Probe, EEvent::After); !recorded)
        {
            return recorded;
        }

        if (output->Value != input->Value * 2)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    information::SemanticValue MakeOutput(const SProbe& probe, int value)
    {
        return information::SemanticValue::Bind(*probe.OutputRepresentation,
                                                information::Value::Make<SOutput>(probe, value))
            .value();
    }

    ue::TResult<void> Execute(information::ValueView state, contracts::ArgumentSequenceView inputs,
                              invocation::InvocationOutputWriter& writer)
    {
        const auto* probe = state.TryGet<SProbe>();
        const auto* input = ReadInput(inputs);

        if (probe == nullptr || input == nullptr || input->Probe != probe)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        probe->Events.push_back(EEvent::Execution);

        if (probe->OutputMode == EOutputMode::Missing)
        {
            return FailAt(*probe, EEvent::Execution);
        }

        const auto name = probe->OutputMode == EOutputMode::Unknown ? "unknown" : "output";
        const int value =
            probe->OutputMode == EOutputMode::Incorrect ? input->Value + 1 : input->Value * 2;
        const auto added = writer.Add(name, MakeOutput(*probe, value));

        if (probe->OutputMode == EOutputMode::Unknown)
        {
            if (added)
            {
                return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
            }

            // Deliberately ignore the writer failure to exercise sticky refusal.
            return FailAt(*probe, EEvent::Execution);
        }

        if (!added)
        {
            return added;
        }

        if (probe->OutputMode == EOutputMode::Duplicate)
        {
            const auto duplicate = writer.Add("output", MakeOutput(*probe, value));

            if (duplicate)
            {
                return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
            }
        }

        return FailAt(*probe, EEvent::Execution);
    }

    ue::TResult<void> Admit(const ContributionBinding& binding, const InvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView inputs,
                            contracts::SArgumentValidationPolicy policy)
    {
        const auto* probe = endpoint.State().TryGet<SProbe>();
        const auto* input = ReadInput(inputs);

        if (probe == nullptr || input == nullptr || input->Probe != probe ||
            endpoint.Operation() != Execute || !policy.RequireContentValidation ||
            &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return Record(*probe, EEvent::Admission);
    }

    ue::TResult<contracts::SPropertyAssessment>
    Assess(const InvocationEndpoint& endpoint, const contracts::ContractDescriptor& descriptor,
           const contracts::ContractProperty& property, contracts::ArgumentSequenceView inputs)
    {
        const auto* probe = endpoint.State().TryGet<SProbe>();
        const auto* input = ReadInput(inputs);
        const auto offered = endpoint.Contribution().Contract();

        if (probe == nullptr || input == nullptr || input->Probe != probe || !offered ||
            &descriptor != &offered->Signature().Descriptor() ||
            property.Kind() != contracts::EContractPropertyKind::Guarantee ||
            property.Requirement() != contracts::EPropertyRequirement::RequireVerification)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (const auto recorded = Record(*probe, EEvent::Assessment); !recorded)
        {
            return std::unexpected(recorded.error());
        }

        return contracts::SPropertyAssessment{.Supported = true, .Verified = probe->Evidence};
    }

    information::RepresentationDescriptor MakeRepresentationDescriptor(std::string_view name)
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.invocation").value(), {1, 0, 0})
                .value();

        return information::RepresentationDescriptor::Create(
                   information::RepresentationId::Parse(name).value(), {1, 0, 0}, semantic)
            .value();
    }

    contracts::ContractDescriptor MakeContractDescriptor()
    {
        return contracts::ContractDescriptor::Create(
                   information::ContractId::Parse("example.checked_invocation").value(), {1, 0, 0})
            .value();
    }

    contributions::ContributionDescriptor MakeDescriptor()
    {
        return contributions::ContributionDescriptor::Create(
                   information::ContributionId::Parse("example.checked_invocation.native").value(),
                   {1, 0, 0}, information::ContributionKindId::Parse("example.native").value())
            .value();
    }

    struct SFixture
    {
        SProbe Probe{};
        information::NativeRepresentation InputRepresentation =
            information::NativeRepresentation::CreateValidated<SInput, ValidateInput>(
                MakeRepresentationDescriptor("example.invocation.input"))
                .value();
        information::NativeRepresentation OutputRepresentation =
            information::NativeRepresentation::CreateValidated<SOutput, ValidateOutput>(
                MakeRepresentationDescriptor("example.invocation.output"))
                .value();
        contracts::ContractSignature Signature =
            contracts::ContractSignature::Create(
                MakeContractDescriptor(),
                {contracts::InformationRequirement::Create(
                     "input", InputRepresentation, contracts::EInformationPresence::Required)
                     .value()},
                {contracts::InformationRequirement::Create(
                     "output", OutputRepresentation, contracts::EInformationPresence::Required)
                     .value()})
                .value();
        contracts::ContractConditions Conditions =
            contracts::ContractConditions::Create(
                Signature, {contracts::ContractCondition::Create(
                                "pre", contracts::EConditionPhase::Precondition, CheckBefore)
                                .value(),
                            contracts::ContractCondition::Create(
                                "post", contracts::EConditionPhase::Postcondition, CheckAfter)
                                .value()})
                .value();
        contracts::ContractDeclarations Declarations =
            contracts::ContractDeclarations::Create(
                Signature.Descriptor(),
                {contracts::ContractProperty::Create(
                     information::ContractPropertyId::Parse("example.result").value(),
                     contracts::EContractPropertyKind::Guarantee,
                     contracts::EPropertyRequirement::RequireVerification)
                     .value()},
                CompleteCoverage)
                .value();
        contracts::ContractView Contract =
            contracts::ContractView::Create(Signature, {.Conditions = std::cref(Conditions),
                                                        .Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor Descriptor = MakeDescriptor();
        contributions::ContributionView Contribution =
            contributions::ContributionView::Create(Descriptor, Contract).value();
        ContributionBinding Binding = ContributionBinding::Create(Contract, Contribution).value();
        SInput Input{&Probe, 7};
        std::array<contracts::SNamedArgument, 1> Arguments{contracts::SNamedArgument{
            "input", information::SemanticValueView::Bind(InputRepresentation,
                                                          information::ValueView::Borrow(Input))
                         .value()}};
        InvocationEndpoint Endpoint =
            InvocationEndpoint::Create(Contribution, Execute, information::ValueView::Borrow(Probe))
                .value();

        SFixture()
        {
            Probe.OutputRepresentation = &OutputRepresentation;
        }

        SFixture(const SFixture&) = delete;
        SFixture(SFixture&&) = delete;
        SFixture& operator=(const SFixture&) = delete;
        SFixture& operator=(SFixture&&) = delete;
    };

    constexpr SInvocationPolicy CompletePolicy{
        .Admit = Admit, .AssessProperty = Assess, .Arguments = {.RequireContentValidation = true}};

    struct SFailureCase
    {
        EEvent Event;
        EInvocationPhase Phase;
        std::size_t EventCount;
        unsigned int Destroyed;
        bool BehaviorCalled;
    };

    constexpr std::array FailureCases{
        SFailureCase{EEvent::Admission, EInvocationPhase::Admission, 1, 0, false},
        SFailureCase{EEvent::Assessment, EInvocationPhase::MandatoryProperties, 2, 0, false},
        SFailureCase{EEvent::InputContent, EInvocationPhase::BeforeExecution, 3, 0, false},
        SFailureCase{EEvent::Before, EInvocationPhase::BeforeExecution, 4, 0, false},
        SFailureCase{EEvent::Execution, EInvocationPhase::Execution, 5, 1, true},
        SFailureCase{EEvent::OutputContent, EInvocationPhase::AfterExecution, 7, 1, true},
        SFailureCase{EEvent::After, EInvocationPhase::AfterExecution, 8, 1, true}};

    bool TestSuccessfulInvocation()
    {
        const SFixture fixture;

        for (unsigned int attempt = 0; attempt < 2; ++attempt)
        {
            fixture.Probe.Events.clear();

            {
                const auto result =
                    Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

                if (!Check(result && result->Arguments().size() == 1 &&
                               HasTrace(fixture.Probe, ExpectedTrace.size()) &&
                               fixture.Probe.Destroyed == attempt,
                           "Successful invocation follows the exact pipeline"))
                {
                    return false;
                }

                const auto* argument = result->Find("output");
                const auto* output =
                    argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<SOutput>();

                if (!Check(output != nullptr && output->Value == 14 &&
                               output->Probe == &fixture.Probe,
                           "Validated nonmovable payload remains owned by the result"))
                {
                    return false;
                }
            }

            if (!Check(fixture.Probe.Destroyed == attempt + 1, "Result releases ownership once"))
            {
                return false;
            }
        }

        return true;
    }

    bool TestAdmissionRefusal()
    {
        const SFixture fixture;
        const auto otherDescriptor = MakeDescriptor();
        const auto otherContribution =
            contributions::ContributionView::Create(otherDescriptor, fixture.Contract).value();
        const auto otherEndpoint =
            InvocationEndpoint::Create(otherContribution, Execute,
                                       information::ValueView::Borrow(fixture.Probe))
                .value();

        return Check(HasFailure(Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments),
                                EInvocationPhase::Admission,
                                std::make_error_code(std::errc::permission_denied), false) &&
                         HasFailure(Invoke(fixture.Binding, fixture.Endpoint, {}, CompletePolicy),
                                    EInvocationPhase::Admission,
                                    std::make_error_code(std::errc::invalid_argument), false) &&
                         HasFailure(Invoke(fixture.Binding, otherEndpoint, fixture.Arguments,
                                           CompletePolicy),
                                    EInvocationPhase::Admission,
                                    std::make_error_code(std::errc::operation_not_supported),
                                    false) &&
                         fixture.Probe.Events.empty() && fixture.Probe.Destroyed == 0,
                     "Pure structural refusals and missing admission run no callbacks");
    }

    bool TestMandatoryEvidence()
    {
        SFixture fixture;
        auto policy = CompletePolicy;
        policy.AssessProperty = nullptr;
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);
        const auto missing = Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, policy);

        if (!Check(HasFailure(missing, EInvocationPhase::MandatoryProperties, unsupported, false) &&
                       HasTrace(fixture.Probe, 1),
                   "Missing mandatory evidence fails closed after admission"))
        {
            return false;
        }

        fixture.Probe.Events.clear();
        fixture.Probe.Evidence = false;
        const auto insufficient =
            Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

        return Check(
            HasFailure(insufficient, EInvocationPhase::MandatoryProperties, unsupported, false) &&
                HasTrace(fixture.Probe, 2) && fixture.Probe.Destroyed == 0,
            "Insufficient evidence does not reach content or business callbacks");
    }

    bool TestCallbackErrors()
    {
        for (const auto& test : FailureCases)
        {
            for (const auto mode : {EFailureMode::Error, EFailureMode::Zero})
            {
                SFixture fixture;
                fixture.Probe.FailureAt = test.Event;
                fixture.Probe.FailureMode = mode;
                const auto error = mode == EFailureMode::Error
                                       ? std::make_error_code(std::errc::io_error)
                                       : ue::make_error_code(ue::EErrorCode::InvalidState);
                const auto result =
                    Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

                if (!Check(HasFailure(result, test.Phase, error, test.BehaviorCalled) &&
                               HasTrace(fixture.Probe, test.EventCount) &&
                               fixture.Probe.Destroyed == test.Destroyed,
                           "Callback failure preserves phase, error and cleanup"))
                {
                    return false;
                }
            }
        }

        return true;
    }

    bool TestExceptions()
    {
        for (const auto& test : FailureCases)
        {
            SFixture fixture;
            fixture.Probe.FailureAt = test.Event;
            fixture.Probe.FailureMode = EFailureMode::Exception;

            try
            {
                const auto result =
                    Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

                return Check(false, result.has_value()
                                        ? "Callback returned success instead of throwing"
                                        : "Callback returned failure instead of throwing");
            }
            catch (const std::runtime_error&)
            {
                if (!Check(HasTrace(fixture.Probe, test.EventCount) &&
                               fixture.Probe.Destroyed == test.Destroyed,
                           "Callback exception propagates with RAII cleanup"))
                {
                    return false;
                }
            }
        }

        return true;
    }

    bool TestOutputFailures()
    {
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        for (const auto mode : {EOutputMode::Missing, EOutputMode::Unknown, EOutputMode::Duplicate})
        {
            SFixture fixture;
            fixture.Probe.OutputMode = mode;
            const auto result =
                Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);
            const unsigned int destroyed = mode == EOutputMode::Missing   ? 0U
                                           : mode == EOutputMode::Unknown ? 1U
                                                                          : 2U;

            if (!Check(HasFailure(result, EInvocationPhase::OutputConstruction, invalid, true) &&
                           HasTrace(fixture.Probe, 5) && fixture.Probe.Destroyed == destroyed,
                       "Missing or rejected output cannot be published"))
            {
                return false;
            }
        }

        return true;
    }

    bool TestBusinessErrorPrecedence()
    {
        SFixture fixture;
        fixture.Probe.OutputMode = EOutputMode::Unknown;
        fixture.Probe.FailureAt = EEvent::Execution;
        fixture.Probe.FailureMode = EFailureMode::Error;
        const auto result =
            Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

        return Check(HasFailure(result, EInvocationPhase::Execution,
                                std::make_error_code(std::errc::io_error), true) &&
                         HasTrace(fixture.Probe, 5) && fixture.Probe.Destroyed == 1,
                     "Explicit business failure takes precedence over writer failure");
    }

    bool TestInvalidPostcondition()
    {
        SFixture fixture;
        fixture.Probe.OutputMode = EOutputMode::Incorrect;
        const auto result =
            Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

        return Check(HasFailure(result, EInvocationPhase::AfterExecution,
                                std::make_error_code(std::errc::result_out_of_range), true) &&
                         HasTrace(fixture.Probe, ExpectedTrace.size()) &&
                         fixture.Probe.Destroyed == 1,
                     "A structurally valid but incorrect output is not published");
    }

    bool TestInputRevalidation()
    {
        SFixture fixture;
        fixture.Probe.RejectRevalidation = true;
        const auto result =
            Invoke(fixture.Binding, fixture.Endpoint, fixture.Arguments, CompletePolicy);

        return Check(HasFailure(result, EInvocationPhase::AfterExecution,
                                std::make_error_code(std::errc::io_error), true) &&
                         HasTrace(fixture.Probe, 6) && fixture.Probe.Destroyed == 1,
                     "Failed input revalidation prevents output validation and publication");
    }

    bool TestEmptyInvocation()
    {
        const auto signature =
            contracts::ContractSignature::Create(MakeContractDescriptor(), {}, {}).value();
        const auto declarations =
            contracts::ContractDeclarations::Create(signature.Descriptor(), {}, CompleteCoverage)
                .value();
        const auto contract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();
        const auto descriptor = MakeDescriptor();
        const auto contribution =
            contributions::ContributionView::Create(descriptor, contract).value();
        const auto binding = ContributionBinding::Create(contract, contribution).value();
        const auto endpoint =
            InvocationEndpoint::Create(
                contribution,
                [](information::ValueView state, contracts::ArgumentSequenceView inputs,
                   invocation::InvocationOutputWriter&) -> ue::TResult<void>
                {
                    if (state.HasValue() || !inputs.empty())
                    {
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                    }

                    return {};
                })
                .value();
        const auto result =
            Invoke(binding, endpoint, {},
                   {.Admit = [](const ContributionBinding&, const InvocationEndpoint&,
                                contracts::ArgumentSequenceView,
                                contracts::SArgumentValidationPolicy) -> ue::TResult<void>
                    { return {}; }});

        return Check(result && result->Arguments().empty(),
                     "A stateless invocation with no mandatory properties or outputs succeeds");
    }
} // namespace

int main()
{
    const std::array results{
        TestSuccessfulInvocation(),    TestAdmissionRefusal(),     TestMandatoryEvidence(),
        TestCallbackErrors(),          TestExceptions(),           TestOutputFailures(),
        TestBusinessErrorPrecedence(), TestInvalidPostcondition(), TestInputRevalidation(),
        TestEmptyInvocation()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "EInvocationPhase: size=" << sizeof(EInvocationPhase)
              << ", alignment=" << alignof(EInvocationPhase) << '\n';
    std::cout << "SInvocationFailure: size=" << sizeof(invocation::SInvocationFailure)
              << ", alignment=" << alignof(invocation::SInvocationFailure) << '\n';
    std::cout << "SInvocationPolicy: size=" << sizeof(SInvocationPolicy)
              << ", alignment=" << alignof(SInvocationPolicy) << '\n';
    std::cout << "InvocationResult: size=" << sizeof(InvocationResult)
              << ", alignment=" << alignof(InvocationResult) << '\n';

    return EXIT_SUCCESS;
}
