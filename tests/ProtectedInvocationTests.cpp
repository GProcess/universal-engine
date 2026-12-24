#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/composition/ControlPlan.hpp>
#include <ue/composition/RecursiveExecution.hpp>
#include <ue/composition/SequencePlan.hpp>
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
#include <ue/extension/ExtensionPoints.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationOutputs.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <array>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    namespace authority = ue::authority;
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using authority::AuthorityGrant;
    using authority::ProtectedOperation;
    using invocation::EInvocationPhase;
    using invocation::InvocationResult;
    using invocation::ProtectedEffectAccess;
    using invocation::ProtectedInvocationEndpoint;

    static_assert(!std::is_default_constructible_v<ProtectedEffectAccess>);
    static_assert(!std::is_copy_constructible_v<ProtectedEffectAccess>);
    static_assert(!std::is_move_constructible_v<ProtectedEffectAccess>);
    static_assert(!std::is_copy_assignable_v<ProtectedEffectAccess>);
    static_assert(!std::is_move_assignable_v<ProtectedEffectAccess>);
    static_assert(!std::is_default_constructible_v<ProtectedInvocationEndpoint>);

    enum class EEvent
    {
        Admission,
        Target,
        Assessment,
        Input,
        Before,
        Business,
        Native,
        Output,
        After
    };

    enum class EMode
    {
        Normal,
        DenyAdmission,
        ZeroAdmission,
        InsufficientEvidence,
        BeforeFailure,
        ForeignTarget,
        WrongRequest,
        LostGrant,
        BusinessFailure,
        NativeFailure,
        MissingOutput,
        AfterFailure,
        NativeException,
        AuthorityException
    };

    struct SProbe
    {
        EMode Mode = EMode::Normal;
        std::vector<EEvent> Events;
        unsigned int NativeCalls = 0;
        unsigned int ForeignCalls = 0;
        unsigned int Destroyed = 0;
        bool InBusiness = false;
        bool Sticky = false;
        int Response = -1;
    };

    struct STarget
    {
        SProbe* Probe;
        bool Foreign;
    };

    struct SInput
    {
        SProbe* Probe;
    };

    struct SOutput
    {
        SOutput(SProbe& probe, int value) noexcept : Probe(&probe), Value(value)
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

        SProbe* Probe;
        int Value;
    };

    struct SState
    {
        SProbe* Probe;
        const ProtectedOperation* Operation;
        const ProtectedOperation* Foreign;
        AuthorityGrant* Grant;
        const information::NativeRepresentation* OutputRepresentation;
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool Failed(const InvocationResult& result, EInvocationPhase phase, std::error_code error)
    {
        return !result && result.error().Phase == phase && result.error().Error == error;
    }

    const SInput* ReadInput(contracts::ArgumentSequenceView inputs)
    {
        return inputs.size() == 1 ? inputs.front().Value.NativeView().TryGet<SInput>() : nullptr;
    }

    ue::TResult<void> Observe(const STarget& target)
    {
        auto& probe = *target.Probe;
        probe.Events.push_back(EEvent::Target);

        if (probe.InBusiness && probe.Mode == EMode::AuthorityException)
        {
            throw std::runtime_error{"Authority observation failure"};
        }

        return {};
    }

    ue::TResult<void> Native(STarget& target, const int& request, int& response)
    {
        auto& probe = *target.Probe;
        probe.Events.push_back(EEvent::Native);

        if (target.Foreign)
        {
            ++probe.ForeignCalls;
        }
        else
        {
            ++probe.NativeCalls;
        }

        if (probe.Mode == EMode::NativeException)
        {
            throw std::runtime_error{"Native operation failure"};
        }

        if (probe.Mode == EMode::NativeFailure)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        response = request * 2;
        return {};
    }

    ue::TResult<void> ValidateInput(const SInput& input)
    {
        input.Probe->Events.push_back(EEvent::Input);
        return {};
    }

    ue::TResult<void> ValidateOutput(const SOutput& output)
    {
        output.Probe->Events.push_back(EEvent::Output);
        return {};
    }

    ue::TResult<void> Before(const contracts::SConditionContext& context)
    {
        const auto* input = ReadInput(context.Inputs);

        if (input == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        input->Probe->Events.push_back(EEvent::Before);

        if (input->Probe->Mode == EMode::BeforeFailure)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return {};
    }

    ue::TResult<void> After(const contracts::SConditionContext& context)
    {
        const auto* input = ReadInput(context.Inputs);

        if (input == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        input->Probe->Events.push_back(EEvent::After);

        if (input->Probe->Mode == EMode::AfterFailure)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    ue::TResult<void> Admit(const contributions::ContributionBinding& binding,
                            const ProtectedInvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView inputs, authority::AuthorityScopeView,
                            contracts::SArgumentValidationPolicy policy)
    {
        const auto* state = endpoint.State().TryGet<SState>();
        const auto* input = ReadInput(inputs);

        if (state == nullptr || input == nullptr || input->Probe != state->Probe ||
            !policy.RequireContentValidation ||
            &binding.Contribution().Descriptor() != &endpoint.Effects().Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        state->Probe->Events.push_back(EEvent::Admission);

        if (state->Probe->Mode == EMode::DenyAdmission)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        if (state->Probe->Mode == EMode::ZeroAdmission)
        {
            return std::unexpected(std::error_code{});
        }

        return {};
    }

    ue::TResult<contracts::SPropertyAssessment> Assess(const ProtectedInvocationEndpoint& endpoint,
                                                       const contracts::ContractDescriptor&,
                                                       const contracts::ContractProperty&,
                                                       contracts::ArgumentSequenceView)
    {
        const auto* state = endpoint.State().TryGet<SState>();

        if (state == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        state->Probe->Events.push_back(EEvent::Assessment);

        return contracts::SPropertyAssessment{
            .Supported = true, .Verified = state->Probe->Mode != EMode::InsufficientEvidence};
    }

    ue::TResult<void> Business(information::ValueView value, contracts::ArgumentSequenceView,
                               ProtectedEffectAccess& access,
                               invocation::InvocationOutputWriter& writer)
    {
        const auto* state = value.TryGet<SState>();

        if (state == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        auto& probe = *state->Probe;
        probe.Events.push_back(EEvent::Business);
        probe.InBusiness = true;
        const int request = 7;
        const long wrong = 7;
        auto input = information::ValueView::Borrow(request);
        auto output = information::MutableValueView::Borrow(probe.Response);

        if (probe.Mode == EMode::WrongRequest)
        {
            input = information::ValueView::Borrow(wrong);
        }

        const auto& target =
            probe.Mode == EMode::ForeignTarget || probe.Mode == EMode::BusinessFailure
                ? *state->Foreign
                : *state->Operation;

        // Deliberately invalidate the live grant after successful preflight.
        // This exercises refusal without relying on dangling objects.
        if (probe.Mode == EMode::LostGrant)
        {
            const auto transferred = std::move(*state->Grant);

            if (!transferred.HasValue())
            {
                return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
            }
        }

        if (probe.Mode == EMode::AuthorityException)
        {
            try
            {
                const auto result = access.Perform(target, input, output);

                if (result)
                {
                    return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
                }

                return result;
            }
            catch (const std::runtime_error&)
            {
                const auto next = access.Perform(*state->Operation, input, output);
                probe.Sticky =
                    !next && next.error() == ue::make_error_code(ue::EErrorCode::InvalidState);
            }
        }
        else
        {
            const auto performed = access.Perform(target, input, output);

            if (!performed)
            {
                if (probe.Mode == EMode::NativeFailure)
                {
                    if (performed.error() != std::make_error_code(std::errc::io_error))
                    {
                        return performed;
                    }

                    // An authorized operational error can be handled and retried.
                    const auto again = access.Perform(target, input, output);

                    if (again || again.error() != performed.error())
                    {
                        return std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState));
                    }
                }
                else
                {
                    const auto next = access.Perform(
                        *state->Operation, information::ValueView::Borrow(request), output);
                    probe.Sticky = !next && next.error() == performed.error();
                }
            }
        }

        if (probe.Mode == EMode::BusinessFailure)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        if (probe.Mode == EMode::MissingOutput)
        {
            return {};
        }

        auto owned = information::SemanticValue::Bind(
            *state->OutputRepresentation, information::Value::Make<SOutput>(probe, probe.Response));

        if (!owned)
        {
            return std::unexpected(owned.error());
        }

        return writer.Add("output", std::move(*owned));
    }

    information::RepresentationDescriptor MakeRepresentation(std::string_view name)
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("test.protected").value(), {1, 0, 0})
                .value();

        return information::RepresentationDescriptor::Create(
                   information::RepresentationId::Parse(name).value(), {1, 0, 0}, semantic)
            .value();
    }

    contracts::ContractProperty Property(
        std::string_view id, contracts::EContractPropertyKind kind,
        contracts::EPropertyRequirement requirement = contracts::EPropertyRequirement::Descriptive)
    {
        return contracts::ContractProperty::Create(
                   information::ContractPropertyId::Parse(id).value(), kind, requirement)
            .value();
    }

    struct SFixture
    {
        SProbe Probe;
        information::NativeRepresentation InputRepresentation =
            information::NativeRepresentation::CreateValidated<SInput, ValidateInput>(
                MakeRepresentation("test.protected.input"))
                .value();
        information::NativeRepresentation OutputRepresentation =
            information::NativeRepresentation::CreateValidated<SOutput, ValidateOutput>(
                MakeRepresentation("test.protected.output"))
                .value();
        contracts::ContractSignature Signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("test.protected.invoke").value(), {1, 0, 0})
                    .value(),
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
                                "pre", contracts::EConditionPhase::Precondition, Before)
                                .value(),
                            contracts::ContractCondition::Create(
                                "post", contracts::EConditionPhase::Postcondition, After)
                                .value()})
                .value();
        contracts::ContractDeclarations Declarations =
            contracts::ContractDeclarations::Create(
                Signature.Descriptor(),
                {Property("test.effect.read", contracts::EContractPropertyKind::Effect),
                 Property("test.authority.read",
                          contracts::EContractPropertyKind::AuthorityRequirement),
                 Property("test.guarantee", contracts::EContractPropertyKind::Guarantee,
                          contracts::EPropertyRequirement::RequireVerification)},
                {.Effects = contracts::EDeclarationCoverage::Complete,
                 .Authority = contracts::EDeclarationCoverage::Complete})
                .value();
        contracts::ContractView Contract =
            contracts::ContractView::Create(Signature, {.Conditions = std::cref(Conditions),
                                                        .Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor Descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("test.protected.native").value(), {1, 0, 0},
                information::ContributionKindId::Parse("test.native").value())
                .value();
        contributions::ContributionView Contribution =
            contributions::ContributionView::Create(Descriptor, Contract).value();
        contributions::ContributionBinding Binding =
            contributions::ContributionBinding::Create(Contract, Contribution).value();
        ProtectedOperation Operation = MakeOperation(false);
        ProtectedOperation Foreign = MakeOperation(true);
        AuthorityGrant Grant =
            AuthorityGrant::Issue(Operation, Declarations.Properties()[1]).value();
        AuthorityGrant ForeignGrant =
            AuthorityGrant::Issue(Foreign, Declarations.Properties()[1]).value();
        std::array<std::reference_wrapper<const contracts::ContractProperty>, 1> Requirements{
            std::cref(Declarations.Properties()[1])};
        std::array<authority::SEffectBinding, 1> Bindings{
            authority::SEffectBinding{Operation, Requirements}};
        authority::EffectBindings Effects =
            authority::EffectBindings::Create(Contribution, Bindings).value();
        SInput Input{&Probe};
        std::array<contracts::SNamedArgument, 1> Inputs{contracts::SNamedArgument{
            "input", information::SemanticValueView::Bind(InputRepresentation,
                                                          information::ValueView::Borrow(Input))
                         .value()}};
        SState State{&Probe, &Operation, &Foreign, &Grant, &OutputRepresentation};
        ProtectedInvocationEndpoint Endpoint =
            ProtectedInvocationEndpoint::Create(Effects, Business,
                                                information::ValueView::Borrow(State))
                .value();
        std::array<std::reference_wrapper<const AuthorityGrant>, 1> Scope{std::cref(Grant)};

        SFixture()
        {
            Probe.Events.clear();
        }

        ProtectedOperation MakeOperation(bool foreign)
        {
            return ProtectedOperation::Create<STarget, int, int, Observe, Native>(
                       Declarations, Declarations.Properties()[0],
                       information::Value::Make<STarget>(&Probe, foreign))
                .value();
        }

        InvocationResult Call()
        {
            return invocation::InvokeProtected(Binding, Endpoint, Inputs, Scope,
                                               {.Admit = Admit,
                                                .AssessProperty = Assess,
                                                .Arguments = {.RequireContentValidation = true}});
        }
    };

    constexpr invocation::SProtectedInvocationPolicy Policy{
        .Admit = Admit, .AssessProperty = Assess, .Arguments = {.RequireContentValidation = true}};

    bool TestSuccess()
    {
        SFixture fixture;

        {
            const auto result = fixture.Call();
            const std::vector expected{EEvent::Admission, EEvent::Target, EEvent::Assessment,
                                       EEvent::Input,     EEvent::Before, EEvent::Business,
                                       EEvent::Target,    EEvent::Native, EEvent::Input,
                                       EEvent::Output,    EEvent::After};

            if (!Check(result && fixture.Probe.Events == expected &&
                           fixture.Probe.NativeCalls == 1 && fixture.Probe.ForeignCalls == 0 &&
                           fixture.Probe.Destroyed == 0,
                       "Exact protected invocation order"))
            {
                return false;
            }

            const auto* output = result->Find("output");
            const auto* typed =
                output == nullptr ? nullptr : output->Value.NativeView().TryGet<SOutput>();

            if (!Check(typed != nullptr && typed->Value == 14, "Owned protected result"))
            {
                return false;
            }
        }

        return Check(fixture.Probe.Destroyed == 1, "Successful output ownership");
    }

    bool TestEntryGates()
    {
        SFixture fixture;
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);
        const auto copiedDescriptor = fixture.Descriptor;
        const auto copiedContribution =
            contributions::ContributionView::Create(copiedDescriptor, fixture.Contract).value();
        const auto copiedBinding =
            contributions::ContributionBinding::Create(fixture.Contract, copiedContribution)
                .value();

        const auto nullEndpoint = ProtectedInvocationEndpoint::Create(fixture.Effects, nullptr);
        const auto wrong = invocation::InvokeProtected(copiedBinding, fixture.Endpoint,
                                                       fixture.Inputs, fixture.Scope, Policy);
        const auto invalid = invocation::InvokeProtected(fixture.Binding, fixture.Endpoint, {},
                                                         fixture.Scope, Policy);
        const auto missing = invocation::InvokeProtected(fixture.Binding, fixture.Endpoint,
                                                         fixture.Inputs, fixture.Scope);

        if (!Check(!nullEndpoint &&
                       nullEndpoint.error() == std::make_error_code(std::errc::invalid_argument) &&
                       Failed(wrong, EInvocationPhase::Admission, unsupported) && !invalid &&
                       invalid.error().Phase == EInvocationPhase::Admission &&
                       Failed(missing, EInvocationPhase::Admission, denied) &&
                       fixture.Probe.Events.empty(),
                   "Pure entry gates precede all callbacks"))
        {
            return false;
        }

        const std::array foreignScope{std::cref(fixture.ForeignGrant)};
        const auto foreign = invocation::InvokeProtected(fixture.Binding, fixture.Endpoint,
                                                         fixture.Inputs, foreignScope, Policy);

        return Check(Failed(foreign, EInvocationPhase::Admission, denied) &&
                         fixture.Probe.Events == std::vector{EEvent::Admission} &&
                         !foreign.error().BehaviorCalled(),
                     "Admission is not authority");
    }

    bool TestPreExecutionFailures()
    {
        for (const auto mode : {EMode::DenyAdmission, EMode::ZeroAdmission,
                                EMode::InsufficientEvidence, EMode::BeforeFailure})
        {
            SFixture fixture;
            fixture.Probe.Mode = mode;
            const auto result = fixture.Call();
            auto phase = EInvocationPhase::Admission;
            auto error = std::make_error_code(std::errc::permission_denied);
            std::vector expected{EEvent::Admission};

            if (mode == EMode::ZeroAdmission)
            {
                error = ue::make_error_code(ue::EErrorCode::InvalidState);
            }

            if (mode == EMode::InsufficientEvidence || mode == EMode::BeforeFailure)
            {
                expected.push_back(EEvent::Target);
                expected.push_back(EEvent::Assessment);
                phase = EInvocationPhase::MandatoryProperties;
                error = std::make_error_code(std::errc::operation_not_supported);
            }

            if (mode == EMode::BeforeFailure)
            {
                expected.push_back(EEvent::Input);
                expected.push_back(EEvent::Before);
                phase = EInvocationPhase::BeforeExecution;
                error = std::make_error_code(std::errc::io_error);
            }

            if (!Check(Failed(result, phase, error) && !result.error().BehaviorCalled() &&
                           fixture.Probe.Events == expected && fixture.Probe.NativeCalls == 0,
                       "Ordered pre-execution failures"))
            {
                return false;
            }
        }

        return true;
    }

    bool TestStickyRefusals()
    {
        for (const auto mode : {EMode::ForeignTarget, EMode::WrongRequest, EMode::LostGrant,
                                EMode::BusinessFailure, EMode::AuthorityException})
        {
            SFixture fixture;
            fixture.Probe.Mode = mode;
            const auto result = fixture.Call();
            auto error = std::make_error_code(std::errc::operation_not_supported);

            if (mode == EMode::WrongRequest)
            {
                error = std::make_error_code(std::errc::invalid_argument);
            }
            else if (mode == EMode::LostGrant)
            {
                error = std::make_error_code(std::errc::permission_denied);
            }
            else if (mode == EMode::BusinessFailure)
            {
                error = std::make_error_code(std::errc::io_error);
            }
            else if (mode == EMode::AuthorityException)
            {
                error = ue::make_error_code(ue::EErrorCode::InvalidState);
            }

            const unsigned int destroyed = mode == EMode::BusinessFailure ? 0U : 1U;

            if (!Check(Failed(result, EInvocationPhase::Execution, error) &&
                           result.error().BehaviorCalled() && fixture.Probe.Sticky &&
                           fixture.Probe.NativeCalls == 0 && fixture.Probe.ForeignCalls == 0 &&
                           fixture.Probe.Response == -1 && fixture.Probe.Destroyed == destroyed,
                       "Sticky enforcement refusal, business precedence and cleanup"))
            {
                return false;
            }
        }

        return true;
    }

    bool TestOperationalErrors()
    {
        SFixture fixture;
        fixture.Probe.Mode = EMode::NativeFailure;
        const auto result = fixture.Call();

        return Check(result && fixture.Probe.NativeCalls == 2 && !fixture.Probe.Sticky &&
                         fixture.Probe.Response == -1,
                     "Handled authorized operational errors do not poison enforcement");
    }

    bool TestLaterFailures()
    {
        for (const auto mode : {EMode::MissingOutput, EMode::AfterFailure})
        {
            SFixture fixture;
            fixture.Probe.Mode = mode;
            const auto result = fixture.Call();
            const auto phase = mode == EMode::MissingOutput ? EInvocationPhase::OutputConstruction
                                                            : EInvocationPhase::AfterExecution;

            if (!Check(!result && result.error().Phase == phase &&
                           result.error().BehaviorCalled() && fixture.Probe.NativeCalls == 1 &&
                           fixture.Probe.Response == 14 &&
                           fixture.Probe.Destroyed == (mode == EMode::AfterFailure ? 1U : 0U),
                       "Later failure does not roll back an authorized effect"))
            {
                return false;
            }
        }

        return true;
    }

    bool TestNativeException()
    {
        SFixture fixture;
        fixture.Probe.Mode = EMode::NativeException;

        try
        {
            const auto result = fixture.Call();

            return Check(false, result ? "Unexpected success" : "Expected a native exception");
        }
        catch (const std::runtime_error&)
        {
            return Check(fixture.Probe.NativeCalls == 1 && fixture.Probe.Destroyed == 0,
                         "Native exception propagates");
        }
    }
    struct SSequenceProbe
    {
        authority::AuthorityRevoker* Revoker;
        bool Revoke;
        unsigned int Calls = 0;
    };

    ue::TResult<void> AdmitOuter(const ue::composition::CompositionDefinition&,
                                 contracts::ArgumentSequenceView)
    {
        return {};
    }

    ue::TResult<contracts::SPropertyAssessment> AssessOuter(const contracts::ContractDescriptor&,
                                                            const contracts::ContractProperty&)
    {
        return contracts::SPropertyAssessment{.Supported = true, .Verified = true};
    }

    ue::TResult<void> AdmitPlain(const contributions::ContributionBinding&,
                                 const invocation::InvocationEndpoint&,
                                 contracts::ArgumentSequenceView,
                                 contracts::SArgumentValidationPolicy)
    {
        return {};
    }

    ue::TResult<void> BeforeProtected(information::ValueView value, contracts::ArgumentSequenceView,
                                      invocation::InvocationOutputWriter&)
    {
        const auto* state = value.TryGet<SSequenceProbe>();
        if (state == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        // Host-side test probe revokes an existing grant, never issues one.
        if (state->Revoke)
        {
            return state->Revoker->Revoke();
        }

        return {};
    }

    bool TestProtectedSequence()
    {
        namespace comp = ue::composition;
        for (const int mode : {0, 1, 2, 3, 4, 5})
        {
            SFixture fixture;
            auto controlled = authority::SControlledAuthority::Issue(
                                  fixture.Operation, fixture.Declarations.Properties()[1])
                                  .value();
            const std::array scope{std::cref(controlled.Grant)};
            const auto signature =
                contracts::ContractSignature::Create(
                    contracts::ContractDescriptor::Create(
                        information::ContractId::Parse("test.sequence.before").value(), {1, 0, 0})
                        .value(),
                    {}, {})
                    .value();
            const auto declarations = contracts::ContractDeclarations::Create(
                                          signature.Descriptor(), {},
                                          {.Effects = contracts::EDeclarationCoverage::Complete,
                                           .Authority = contracts::EDeclarationCoverage::Complete})
                                          .value();
            const auto view = contracts::ContractView::Create(
                                  signature, {.Declarations = std::cref(declarations)})
                                  .value();
            const auto descriptor =
                contributions::ContributionDescriptor::Create(
                    information::ContributionId::Parse("test.sequence.before.native").value(),
                    {1, 0, 0}, information::ContributionKindId::Parse("test.native").value())
                    .value();
            const auto contribution =
                contributions::ContributionView::Create(descriptor, view).value();
            const auto binding =
                contributions::ContributionBinding::Create(view, contribution).value();
            const SSequenceProbe state{&controlled.Revoker, mode == 2 || mode == 5};
            const auto endpoint =
                invocation::InvocationEndpoint::Create(contribution, BeforeProtected,
                                                       information::ValueView::Borrow(state))
                    .value();

            const std::array nodes{comp::SNodeSpec{"before", view},
                                   comp::SNodeSpec{"protected", fixture.Contract}};
            const std::array links{
                comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "input"},
                                      {comp::EPortRole::NodeInput, "protected", "input"}},
                comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "protected", "output"},
                                      {comp::EPortRole::CompositionOutput, "", "output"}}};
            const auto graph = comp::CompositionDefinition::Create(fixture.Contract, nodes, links,
                                                                   {2, 2, 4, 4096, 8})
                                   .value();
            const authority::AuthorityScopeView selected =
                mode == 1 || mode == 4 ? authority::AuthorityScopeView{}
                                       : authority::AuthorityScopeView{scope};
            const std::array steps{
                comp::SSequenceStep{0, binding,
                                    comp::SNativeSequenceEndpoint{endpoint, {.Admit = AdmitPlain}}},
                comp::SSequenceStep{
                    1, fixture.Binding,
                    comp::SProtectedSequenceEndpoint{fixture.Endpoint, selected, Policy}}};
            const auto plan = comp::SequencePlan::Create(graph, steps);
            if (!Check(plan.has_value(), "Protected sequence plan"))
            {
                return false;
            }

            fixture.Probe.Events.clear();
            {
                const comp::SSequencePolicy sequencePolicy{
                    .Admit = AdmitOuter,
                    .AssessProperty = AssessOuter,
                    .Arguments = {.RequireContentValidation = true}};
                const std::array<authority::AuthorityScopeView, 2> scopes{
                    authority::AuthorityScopeView{}, mode == 3
                                                         ? authority::AuthorityScopeView{}
                                                         : authority::AuthorityScopeView{scope}};
                const auto result =
                    mode < 3 ? plan->Execute(fixture.Inputs, sequencePolicy)
                             : plan->ExecuteScoped(fixture.Inputs, sequencePolicy, scopes);
                if (mode == 0 || mode == 4)
                {
                    if (!Check(result && fixture.Probe.NativeCalls == 1 &&
                                   result->Find("output") != nullptr &&
                                   result->Find("output")->Value.NativeView().TryGet<SOutput>() !=
                                       nullptr &&
                                   result->Find("output")
                                           ->Value.NativeView()
                                           .TryGet<SOutput>()
                                           ->Value == 14,
                               "Protected sequence executes mediated effect"))
                    {
                        return false;
                    }
                }
                else if (!Check(!result &&
                                    result.error().Phase == comp::ESequencePhase::NodeInvocation &&
                                    result.error().CompletedNodes == 1 &&
                                    result.error().Node == 1 && result.error().Invocation &&
                                    !result.error().Invocation->BehaviorCalled() &&
                                    result.error().Error ==
                                        std::make_error_code(std::errc::permission_denied) &&
                                    fixture.Probe.NativeCalls == 0,
                                "Missing or revoked authority refused after earlier node"))
                {
                    return false;
                }
            }

            if (!Check(fixture.Probe.Destroyed == (mode == 0 || mode == 4 ? 1U : 0U),
                       "Protected sequence result ownership"))
            {
                return false;
            }
        }

        return true;
    }
    struct SPredicateState
    {
        const information::NativeRepresentation* Boolean;
        bool Select;
    };

    ue::TResult<void> SelectProtected(information::ValueView value, contracts::ArgumentSequenceView,
                                      invocation::InvocationOutputWriter& writer)
    {
        const auto* state = value.TryGet<SPredicateState>();
        if (state == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        auto owned = information::SemanticValue::Bind(
            *state->Boolean, information::Value::Make<bool>(state->Select));
        return writer.Add("condition", std::move(owned.value()));
    }

    ue::TResult<void> AdmitControl(contracts::ContractView, contracts::ArgumentSequenceView)
    {
        return {};
    }

    bool TestProtectedControl()
    {
        namespace comp = ue::composition;
        for (const int mode : {0, 1, 2, 3, 4, 5, 6})
        {
            SFixture fixture;
            auto controlled = authority::SControlledAuthority::Issue(
                                  fixture.Operation, fixture.Declarations.Properties()[1])
                                  .value();
            const std::array scope{std::cref(controlled.Grant)};
            const auto boolean = information::NativeRepresentation::Create<bool>(
                                     MakeRepresentation("test.control.boolean"))
                                     .value();
            const auto signature =
                contracts::ContractSignature::Create(
                    contracts::ContractDescriptor::Create(
                        information::ContractId::Parse("test.control.predicate").value(), {1, 0, 0})
                        .value(),
                    {contracts::InformationRequirement::Create(
                         "input", fixture.InputRepresentation,
                         contracts::EInformationPresence::Required)
                         .value()},
                    {contracts::InformationRequirement::Create(
                         "condition", boolean, contracts::EInformationPresence::Required)
                         .value()})
                    .value();
            const auto declarations = contracts::ContractDeclarations::Create(
                                          signature.Descriptor(), {},
                                          {.Effects = contracts::EDeclarationCoverage::Complete,
                                           .Authority = contracts::EDeclarationCoverage::Complete})
                                          .value();
            const auto view = contracts::ContractView::Create(
                                  signature, {.Declarations = std::cref(declarations)})
                                  .value();
            const auto descriptor =
                contributions::ContributionDescriptor::Create(
                    information::ContributionId::Parse("test.control.predicate.native").value(),
                    {1, 0, 0}, information::ContributionKindId::Parse("test.native").value())
                    .value();
            const auto contribution =
                contributions::ContributionView::Create(descriptor, view).value();
            const auto binding =
                contributions::ContributionBinding::Create(view, contribution).value();
            const SPredicateState state{&boolean, mode != 3 && mode != 6};
            const auto endpoint =
                invocation::InvocationEndpoint::Create(contribution, SelectProtected,
                                                       information::ValueView::Borrow(state))
                    .value();
            const std::array predicateNodes{comp::SNodeSpec{"predicate", view}};
            const std::array predicateLinks{
                comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "input"},
                                      {comp::EPortRole::NodeInput, "predicate", "input"}},
                comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "predicate", "condition"},
                                      {comp::EPortRole::CompositionOutput, "", "condition"}}};
            const auto predicateGraph =
                comp::CompositionDefinition::Create(view, predicateNodes, predicateLinks,
                                                    {1, 2, 4, 4096, 8})
                    .value();
            const std::array predicateSteps{comp::SSequenceStep{
                0, binding, comp::SNativeSequenceEndpoint{endpoint, {.Admit = AdmitPlain}}}};
            const auto predicate =
                comp::SequencePlan::Create(predicateGraph, predicateSteps).value();

            const std::array nodes{comp::SNodeSpec{"protected", fixture.Contract}};
            const std::array links{
                comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "input"},
                                      {comp::EPortRole::NodeInput, "protected", "input"}},
                comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "protected", "output"},
                                      {comp::EPortRole::CompositionOutput, "", "output"}}};
            const auto graph = comp::CompositionDefinition::Create(fixture.Contract, nodes, links,
                                                                   {1, 2, 4, 4096, 8})
                                   .value();
            const authority::AuthorityScopeView selected =
                mode == 1 || mode == 3 || mode == 5 ? authority::AuthorityScopeView{}
                                                    : authority::AuthorityScopeView{scope};
            const std::array steps{comp::SSequenceStep{
                0, fixture.Binding,
                comp::SProtectedSequenceEndpoint{fixture.Endpoint, selected, Policy}}};
            const std::array alternateSteps{comp::SSequenceStep{
                0, fixture.Binding,
                comp::SProtectedSequenceEndpoint{fixture.Endpoint, scope, Policy}}};
            const auto whenTrue = comp::SequencePlan::Create(graph, steps).value();
            const auto whenFalse = comp::SequencePlan::Create(graph, alternateSteps).value();
            const comp::SSequencePolicy protectedPolicy{
                .Admit = AdmitOuter,
                .AssessProperty = AssessOuter,
                .Arguments = {.RequireContentValidation = true}};
            const auto plan = comp::ControlPlan::CreateConditional(
                fixture.Contract, {predicate, {.Admit = AdmitOuter}}, {whenTrue, protectedPolicy},
                {whenFalse, protectedPolicy}, boolean, 2);
            if (!Check(plan.has_value(), "Protected conditional plan"))
            {
                return false;
            }

            const auto emptyDeclarations =
                contracts::ContractDeclarations::Create(
                    fixture.Signature.Descriptor(), {},
                    {.Effects = contracts::EDeclarationCoverage::Complete,
                     .Authority = contracts::EDeclarationCoverage::Complete})
                    .value();
            const auto emptyView =
                contracts::ContractView::Create(fixture.Signature,
                                                {.Declarations = std::cref(emptyDeclarations)})
                    .value();
            if (!Check(!comp::ControlPlan::CreateConditional(
                           emptyView, {predicate, {.Admit = AdmitOuter}},
                           {whenTrue, protectedPolicy}, {whenFalse, protectedPolicy}, boolean, 2),
                       "Outer declaration must cover all potential effects"))
            {
                return false;
            }

            if (mode == 2 && !controlled.Revoker.Revoke())
            {
                return false;
            }

            fixture.Probe.Events.clear();
            {
                const comp::SControlPolicy controlPolicy{
                    .Admit = AdmitControl,
                    .AssessProperty = AssessOuter,
                    .Arguments = {.RequireContentValidation = true}};
                const std::array<authority::AuthorityScopeView, 1> emptyScopes{};
                const std::array<authority::AuthorityScopeView, 1> selectedScopes{
                    authority::AuthorityScopeView{scope}};
                const comp::SControlScopes scopes{
                    emptyScopes,
                    mode == 5 ? comp::SequenceAuthorityScopes{selectedScopes}
                              : comp::SequenceAuthorityScopes{emptyScopes},
                    mode == 6 ? comp::SequenceAuthorityScopes{selectedScopes}
                              : comp::SequenceAuthorityScopes{emptyScopes}};
                const auto result =
                    mode < 4 ? plan->Execute(fixture.Inputs, controlPolicy)
                             : plan->ExecuteScoped(fixture.Inputs, controlPolicy, scopes);
                if (mode == 0 || mode == 3 || mode == 5 || mode == 6)
                {
                    if (!Check(
                            result && result->SelectedBranch() == (mode == 0 || mode == 5) &&
                                result->CompletedInvocations() == 2 &&
                                fixture.Probe.NativeCalls == 1 && result->Arguments().size() == 1 &&
                                result->Arguments().front().Value.NativeView().TryGet<SOutput>() !=
                                    nullptr &&
                                result->Arguments()
                                        .front()
                                        .Value.NativeView()
                                        .TryGet<SOutput>()
                                        ->Value == 14,
                            "Only selected protected branch executes"))
                    {
                        return false;
                    }
                }
                else if (!Check(!result && result.error().Phase == comp::EControlPhase::Branch &&
                                    result.error().Branch == true &&
                                    result.error().CompletedInvocations == 1 &&
                                    result.error().Child && result.error().Child->Invocation &&
                                    !result.error().Child->Invocation->BehaviorCalled() &&
                                    result.error().Error == std::errc::permission_denied &&
                                    fixture.Probe.NativeCalls == 0,
                                "Missing or revoked selected authority refused"))
                {
                    return false;
                }
            }

            if (!Check(fixture.Probe.Destroyed ==
                           (mode == 0 || mode == 3 || mode == 5 || mode == 6 ? 1U : 0U),
                       "Protected conditional ownership"))
            {
                return false;
            }
        }

        return true;
    }

    ue::TResult<void> AdmitComposed(const contributions::ContributionBinding&,
                                    const ue::composition::SComposedEndpoint&,
                                    contracts::ArgumentSequenceView,
                                    contracts::SArgumentValidationPolicy)
    {
        return {};
    }

    bool TestProtectedRecursive()
    {
        namespace comp = ue::composition;
        for (const int mode : {0, 1, 2})
        {
            SFixture fixture;
            auto controlled = authority::SControlledAuthority::Issue(
                                  fixture.Operation, fixture.Declarations.Properties()[1])
                                  .value();
            const std::array scope{std::cref(controlled.Grant)};
            const std::array nodes{comp::SNodeSpec{"protected", fixture.Contract}};
            const std::array links{
                comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "input"},
                                      {comp::EPortRole::NodeInput, "protected", "input"}},
                comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "protected", "output"},
                                      {comp::EPortRole::CompositionOutput, "", "output"}}};
            const auto graph = comp::CompositionDefinition::Create(fixture.Contract, nodes, links,
                                                                   {1, 2, 4, 4096, 8})
                                   .value();
            const std::array steps{comp::SSequenceStep{
                0, fixture.Binding,
                comp::SProtectedSequenceEndpoint{fixture.Endpoint, fixture.Scope, Policy}}};
            const auto plan = comp::SequencePlan::Create(graph, steps).value();
            const auto makeDescriptor = [](std::string_view id)
            {
                return contributions::ContributionDescriptor::Create(
                           information::ContributionId::Parse(id).value(), {1, 0, 0},
                           information::ContributionKindId::Parse("test.composed").value())
                    .value();
            };
            const auto leafDescriptor = makeDescriptor("test.recursive.leaf");
            const auto rootDescriptor = makeDescriptor("test.recursive.root");
            const auto leafView =
                contributions::ContributionView::Create(leafDescriptor, fixture.Contract).value();
            const auto rootView =
                contributions::ContributionView::Create(rootDescriptor, fixture.Contract).value();
            const auto leafBinding =
                contributions::ContributionBinding::Create(fixture.Contract, leafView).value();
            const auto rootBinding =
                contributions::ContributionBinding::Create(fixture.Contract, rootView).value();
            const comp::SSequencePolicy sequencePolicy{
                .Admit = AdmitOuter,
                .AssessProperty = AssessOuter,
                .Arguments = {.RequireContentValidation = true}};
            const comp::SComposedPolicy composedPolicy{
                .Admit = AdmitComposed,
                .AssessProperty = AssessOuter,
                .Arguments = {.RequireContentValidation = true}};
            const comp::SComposedEndpoint leaf{leafView,
                                               comp::SComposedSequence{plan, sequencePolicy}};
            const std::array children{comp::SComposedStep{0, leafBinding, leaf, composedPolicy}};
            const comp::SComposedEndpoint root{rootView, comp::SComposedGraph{graph, children}};
            const std::array<authority::AuthorityScopeView, 1> selected{
                mode == 0 ? authority::AuthorityScopeView{} : authority::AuthorityScopeView{scope}};
            const std::array<comp::ComposedScope, 1> scopes{
                comp::SequenceAuthorityScopes{selected}};
            if (mode == 2 && !controlled.Revoker.Revoke())
            {
                return false;
            }
            {
                const auto result = comp::RecursiveExecution::Execute(
                    rootBinding, root, fixture.Inputs, composedPolicy, scopes, {2, 3, 1});
                if (mode == 1)
                {
                    if (!Check(
                            result && result->CompletedInvocations() == 1 &&
                                fixture.Probe.NativeCalls == 1 && result->Arguments().size() == 1 &&
                                result->Arguments().front().Value.NativeView().TryGet<SOutput>() !=
                                    nullptr,
                            "Explicit nested protected authority succeeds"))
                    {
                        return false;
                    }
                }
                else if (!Check(!result && result.error().Path.size() == 1 &&
                                    result.error().CompletedInvocations == 0 &&
                                    result.error().Error == std::errc::permission_denied &&
                                    fixture.Probe.NativeCalls == 0,
                                "Captured grant never substitutes missing or revoked call scope"))
                {
                    return false;
                }
            }
            if (!Check(fixture.Probe.Destroyed == (mode == 1 ? 1U : 0U),
                       "Nested protected owner release"))
            {
                return false;
            }
        }
        return true;
    }

    ue::TResult<void> AdmitPoint(ue::extension::EPointAction,
                                 const ue::extension::SPointDefinition&,
                                 const contributions::SContributionRegistration*)
    {
        return {};
    }

    ue::TResult<contracts::SPropertyAssessment>
    AssessPoint(const contributions::SContributionRegistration&,
                const contracts::ContractDescriptor&, const contracts::ContractProperty&)
    {
        return contracts::SPropertyAssessment{.Supported = true, .Verified = true};
    }

    bool TestProtectedPoint()
    {
        namespace ext = ue::extension;
        for (const int mode : {0, 1, 2, 3, 4, 5})
        {
            SFixture fixture;
            auto controlled = authority::SControlledAuthority::Issue(
                                  fixture.Operation, fixture.Declarations.Properties()[1])
                                  .value();
            const std::array scope{std::cref(controlled.Grant)};
            const auto ownerDescriptor =
                contributions::ContributionDescriptor::Create(
                    information::ContributionId::Parse("test.point.owner").value(), {1, 0, 0},
                    information::ContributionKindId::Parse("test.owner").value())
                    .value();
            const auto owner = contributions::ContributionView::Create(ownerDescriptor).value();
            const ext::SPointDefinition definition{
                information::ExtensionPointId::Parse("test.point.protected").value(),
                {1, 0, 0},
                owner,
                fixture.Contract};
            ext::PointCatalog catalog{{1, 1}};
            const auto point = catalog.RegisterPoint(std::cref(definition), AdmitPoint).value();
            catalog
                .Associate(point, fixture.Contribution,
                           contributions::EContributionAvailability::Available, AdmitPoint)
                .value();
            if (!Check(!catalog.ResolveAutomatic(point), "Mandatory resolution evidence required"))
            {
                return false;
            }
            const auto binding = catalog.ResolveAutomatic(point, {}, AssessPoint).value();
            if (mode == 2 && !controlled.Revoker.Revoke())
            {
                return false;
            }
            if (mode == 4)
            {
                fixture.Probe.Mode = EMode::InsufficientEvidence;
            }
            if (mode == 5)
            {
                fixture.Probe.Mode = EMode::DenyAdmission;
            }
            fixture.Probe.Events.clear();
            {
                const auto result = catalog.InvokeProtected(
                    binding, mode == 3 ? nullptr : AdmitPoint, fixture.Endpoint, fixture.Inputs,
                    mode == 0 ? authority::AuthorityScopeView{}
                              : authority::AuthorityScopeView{scope},
                    Policy);
                if (mode == 1)
                {
                    if (!Check(result && fixture.Probe.NativeCalls == 1 &&
                                   result->Find("output") != nullptr &&
                                   fixture.Probe.Destroyed == 0,
                               "Point mediates explicit protected authority"))
                    {
                        return false;
                    }
                    catalog
                        .WithdrawAssociation(point, fixture.Descriptor.Id(),
                                             fixture.Descriptor.Version(), AdmitPoint)
                        .value();
                    catalog.WithdrawPoint(point, AdmitPoint).value();
                    if (!Check(result->Find("output")->Value.NativeView().TryGet<SOutput>() !=
                                   nullptr,
                               "Owned protected result remains live after withdrawal"))
                    {
                        return false;
                    }
                }
                else if (!Check(!result && fixture.Probe.NativeCalls == 0 &&
                                    !result.error().BehaviorCalled(),
                                "Point does not bypass authority, mandatory evidence or admission"))
                {
                    return false;
                }
            }
            if (!Check(fixture.Probe.Destroyed == (mode == 1 ? 1U : 0U),
                       "Protected point result lifetime"))
            {
                return false;
            }
        }
        return true;
    }
} // namespace

int main()
{
    const std::array results{TestSuccess(),
                             TestEntryGates(),
                             TestPreExecutionFailures(),
                             TestStickyRefusals(),
                             TestOperationalErrors(),
                             TestLaterFailures(),
                             TestNativeException(),
                             TestProtectedSequence(),
                             TestProtectedControl(),
                             TestProtectedRecursive(),
                             TestProtectedPoint()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "ProtectedInvocationEndpoint: size=" << sizeof(ProtectedInvocationEndpoint)
              << ", alignment=" << alignof(ProtectedInvocationEndpoint) << '\n'
              << "ProtectedEffectAccess: size=" << sizeof(ProtectedEffectAccess)
              << ", alignment=" << alignof(ProtectedEffectAccess) << '\n'
              << "SProtectedInvocationPolicy: size="
              << sizeof(invocation::SProtectedInvocationPolicy)
              << ", alignment=" << alignof(invocation::SProtectedInvocationPolicy) << '\n'
              << "All protected invocation tests passed.\n";

    return EXIT_SUCCESS;
}
