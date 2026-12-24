#include "SequenceFixture.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace
{
    namespace seq = ue::examples::sequence;
    namespace comp = ue::composition;
    namespace fixture = ue::examples::composition;
    namespace contracts = ue::contract;
    namespace information = ue::information;

    using comp::ESequencePhase;
    using ue::invocation::EInvocationPhase;

    static_assert(!std::is_copy_constructible_v<comp::SequencePlan>);
    static_assert(!std::is_copy_constructible_v<comp::SequenceOutputs>);
    static_assert(std::is_nothrow_move_constructible_v<comp::SequenceOutputs>);
    static_assert(!std::is_move_assignable_v<comp::SequenceOutputs>);

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool Failed(const comp::SequenceResult& result, ESequencePhase phase, std::size_t completed,
                std::size_t node, std::error_code error)
    {
        return !result && result.error().Phase == phase &&
               result.error().CompletedNodes == completed && result.error().Node == node &&
               result.error().Error == error;
    }

    ue::TResult<void> RejectFinal(const contracts::SConditionContext&)
    {
        return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
    }

    void TestArithmetic()
    {
        seq::SArithmeticFixture f;
        unsigned int first = 0;
        unsigned int second = 0;
        f.First.State.Calls = &first;
        f.Second.State.Calls = &second;

        const auto before = fixture::ValidationCalls;
        auto created = comp::SequencePlan::Create(f.Definition, f.Steps);
        Require(created && fixture::ValidationCalls == before && first == 0 && second == 0,
                "Pure plan creation");
        auto movedPlan = std::move(*created);
        Require(!created->HasValue() && movedPlan.HasValue(), "Moved plan invalidation");

        auto result = movedPlan.Execute(f.Inputs, seq::Policy);
        Require(result && seq::HasAnswer(result->Arguments(), 42) && first == 1 && second == 1,
                "Arithmetic chain");
        const auto* address = result->Find("output")->Value.NativeView().TryGet<int>();
        auto moved = std::move(*result);
        Require(result->Arguments().empty() &&
                    moved.Find("output")->Value.NativeView().TryGet<int>() == address &&
                    *address == 42,
                "Move preserves owned payload");

        auto reverse = f.Steps;
        std::swap(reverse[0], reverse[1]);
        Require(!comp::SequencePlan::Create(f.Definition, reverse), "Wrong dependency order");
        auto duplicate = f.Steps;
        duplicate[1].Node = 0;
        Require(!comp::SequencePlan::Create(f.Definition, duplicate), "Duplicate node");
        duplicate[1].Node = 2;
        Require(!comp::SequencePlan::Create(f.Definition, duplicate), "Out of range node");
        Require(!comp::SequencePlan::Create(f.Definition, std::span{f.Steps}.first(1)),
                "Missing binding");
        auto wrong = f.Steps;
        wrong[1].Binding = f.First.Binding;
        Require(!comp::SequencePlan::Create(f.Definition, wrong), "Wrong selected endpoint");

        const std::array passthrough{comp::SConnectionSpec{seq::Input, seq::Output}};
        const auto borrowed =
            comp::CompositionDefinition::Create(f.Interface.View, {}, passthrough, fixture::Limits)
                .value();
        Require(!comp::SequencePlan::Create(borrowed, {}), "Borrowed result refused");
        Require(first == 1 && second == 1, "No effects on rejected plans");

        const auto missing = f.Plan.Execute({}, seq::Policy);
        Require(Failed(missing, ESequencePhase::Preflight, 0, comp::NoNode,
                       std::make_error_code(std::errc::invalid_argument)),
                "Missing external input");
        const auto denied = f.Plan.Execute(f.Inputs, {});
        Require(Failed(denied, ESequencePhase::Admission, 0, comp::NoNode,
                       std::make_error_code(std::errc::permission_denied)),
                "Missing outer admission");
        Require(first == 1 && second == 1, "No invocation on refused entry");

        f.First.State.Mode = seq::EMode::Fail;
        const auto firstFailure = f.Plan.Execute(f.Inputs, seq::Policy);
        Require(Failed(firstFailure, ESequencePhase::NodeInvocation, 0, 0,
                       std::make_error_code(std::errc::io_error)) &&
                    firstFailure.error().Invocation->BehaviorCalled() && second == 1,
                "Fail fast at first node");

        f.First.State.Mode = seq::EMode::Normal;
        f.Second.State.Mode = seq::EMode::Fail;
        const auto middle = f.Plan.Execute(f.Inputs, seq::Policy);
        Require(Failed(middle, ESequencePhase::NodeInvocation, 1, 1,
                       std::make_error_code(std::errc::io_error)) &&
                    middle.error().Invocation->Phase == EInvocationPhase::Execution,
                "Retain previous completed progress");
        f.Second.State.Mode = seq::EMode::NoOutput;
        const auto missingOutput = f.Plan.Execute(f.Inputs, seq::Policy);
        Require(!missingOutput && missingOutput.error().CompletedNodes == 1 &&
                    missingOutput.error().Invocation->Phase == EInvocationPhase::OutputConstruction,
                "Preserve output construction failure");
        f.Second.State.Mode = seq::EMode::Normal;

        auto deniedSteps = f.Steps;
        std::get<comp::SNativeSequenceEndpoint>(deniedSteps[1].Endpoint).Policy.Admit =
            seq::DenyNode;
        const auto deniedPlan = comp::SequencePlan::Create(f.Definition, deniedSteps).value();
        const auto deniedNode = deniedPlan.Execute(f.Inputs, seq::Policy);
        Require(Failed(deniedNode, ESequencePhase::NodeInvocation, 1, 1,
                       std::make_error_code(std::errc::permission_denied)) &&
                    !deniedNode.error().Invocation->BehaviorCalled(),
                "Independent node admission");

        std::stop_source stop;
        f.First.State.Stop = &stop;
        const auto cancelled = f.Plan.Execute(f.Inputs, seq::Policy, {.Stop = stop.get_token()});
        Require(Failed(cancelled, ESequencePhase::Boundary, 1, 1,
                       std::make_error_code(std::errc::operation_canceled)),
                "Stop at boundary without rollback");
        f.First.State.Stop = nullptr;
        const auto timed =
            f.Plan.Execute(f.Inputs, seq::Policy, {.Deadline = ue::execution::Deadline::min()});
        Require(Failed(timed, ESequencePhase::Boundary, 0, comp::NoNode,
                       std::make_error_code(std::errc::timed_out)),
                "Expired monotonic deadline");

        const auto conditions =
            contracts::ContractConditions::Create(
                f.Interface.Signature,
                {contracts::ContractCondition::Create(
                     "reject_final", contracts::EConditionPhase::Postcondition, RejectFinal)
                     .value()})
                .value();
        const auto view =
            contracts::ContractView::Create(f.Interface.Signature,
                                            {.Conditions = std::cref(conditions),
                                             .Declarations = std::cref(f.Interface.Declarations)})
                .value();
        const auto graph =
            comp::CompositionDefinition::Create(view, f.Nodes, seq::Chain, fixture::Limits).value();
        const auto plan = comp::SequencePlan::Create(graph, f.Steps).value();
        const auto finalFailure = plan.Execute(f.Inputs, seq::Policy);
        Require(Failed(finalFailure, ESequencePhase::AfterExecution, 2, comp::NoNode,
                       std::make_error_code(std::errc::result_out_of_range)),
                "Final condition refuses publication after both nodes");
    }

    struct SNumber
    {
        SNumber(int value, unsigned int* destroyed) : Value(value), Destroyed(destroyed)
        {
        }

        SNumber(const SNumber&) = delete;
        SNumber(SNumber&&) = delete;

        ~SNumber()
        {
            if (Destroyed != nullptr)
            {
                ++*Destroyed;
            }
        }

        int Value;
        unsigned int* Destroyed;
    };

    struct STrackedState
    {
        const information::NativeRepresentation* Representation;
        unsigned int* Destroyed;
        const SNumber** Observed;
        bool Fail = false;
    };

    ue::TResult<void> Track(information::ValueView value, contracts::ArgumentSequenceView inputs,
                            ue::invocation::InvocationOutputWriter& writer)
    {
        const auto* state = value.TryGet<STrackedState>();
        const auto* number = inputs[0].Value.NativeView().TryGet<SNumber>();

        if (state == nullptr || number == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        *state->Observed = number;
        if (state->Fail)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }
        auto owned = information::SemanticValue::Bind(
            *state->Representation,
            information::Value::Make<SNumber>(number->Value + 1, state->Destroyed));
        return writer.Add("output", std::move(owned.value()));
    }

    void TestOwnership()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.tracked").value(), {1, 0, 0})
                .value();
        const auto representation =
            information::NativeRepresentation::Create<SNumber>(
                information::RepresentationDescriptor::Create(
                    information::RepresentationId::Parse("example.tracked.native").value(),
                    {1, 0, 0}, semantic)
                    .value())
                .value();
        const fixture::SContract interface{"example.tracked_sequence", representation};
        const fixture::SContract contract{"example.tracked_operation", representation};
        const auto descriptor =
            ue::contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("example.tracked_contribution").value(),
                {1, 0, 0}, information::ContributionKindId::Parse("example.native").value())
                .value();
        const auto contribution =
            ue::contributions::ContributionView::Create(descriptor, contract.View).value();
        const auto binding =
            ue::contributions::ContributionBinding::Create(contract.View, contribution).value();
        unsigned int destroyed = 0;
        const SNumber* seenFirst = nullptr;
        const SNumber* seenSecond = nullptr;
        const STrackedState state1{&representation, &destroyed, &seenFirst};
        STrackedState state2{&representation, &destroyed, &seenSecond};
        const auto first = ue::invocation::InvocationEndpoint::Create(
                               contribution, Track, information::ValueView::Borrow(state1))
                               .value();
        const auto second = ue::invocation::InvocationEndpoint::Create(
                                contribution, Track, information::ValueView::Borrow(state2))
                                .value();
        const std::array nodes{comp::SNodeSpec{"first", contract.View},
                               comp::SNodeSpec{"second", contract.View}};
        const auto definition =
            comp::CompositionDefinition::Create(interface.View, nodes, seq::Chain, fixture::Limits)
                .value();
        const std::array steps{
            comp::SSequenceStep{0, binding,
                                comp::SNativeSequenceEndpoint{first, {.Admit = seq::AdmitNode}}},
            comp::SSequenceStep{1, binding,
                                comp::SNativeSequenceEndpoint{second, {.Admit = seq::AdmitNode}}}};
        const auto plan = comp::SequencePlan::Create(definition, steps).value();

        {
            const SNumber input{20, nullptr};
            const std::array arguments{contracts::SNamedArgument{
                "input", information::SemanticValueView::Bind(representation,
                                                              information::ValueView::Borrow(input))
                             .value()}};
            auto result = plan.Execute(arguments, seq::Policy);
            Require(result && seenFirst == &input && seenSecond != nullptr &&
                        seenSecond->Value == 21 && destroyed == 0 &&
                        result->Find("output")->Value.NativeView().TryGet<SNumber>()->Value == 22,
                    "Immovable payload owners survive dependent calls");
            auto moved = std::move(*result);
            Require(moved.Arguments().size() == 1 && destroyed == 0, "No clone or early release");
        }

        Require(destroyed == 2, "All intermediate and result owners released");

        state2.Fail = true;
        const SNumber input{20, nullptr};
        const std::array arguments{contracts::SNamedArgument{
            "input", information::SemanticValueView::Bind(representation,
                                                          information::ValueView::Borrow(input))
                         .value()}};
        const auto failed = plan.Execute(arguments, seq::Policy);
        Require(!failed && failed.error().CompletedNodes == 1 && destroyed == 3,
                "Failed call destroys retained successful node owner");
    }

    void TestOptionalAndFanout()
    {
        seq::SArithmeticFixture f;
        const fixture::SContract optional{"example.optional", f.Representation,
                                          contracts::EInformationPresence::Optional,
                                          contracts::EInformationPresence::Optional};
        seq::SOperation first{"example.optional_first", optional, f.Representation, false};
        first.State.Mode = seq::EMode::NoOutput;
        const fixture::SContract second{"example.optional_sink", f.Representation,
                                        contracts::EInformationPresence::Optional,
                                        contracts::EInformationPresence::Required};
        seq::SOperation last{"example.optional_last", second, f.Representation, false};
        const std::array nodes{comp::SNodeSpec{"first", optional.View},
                               comp::SNodeSpec{"second", second.View}};
        const auto definition = comp::CompositionDefinition::Create(f.Interface.View, nodes,
                                                                    seq::Chain, fixture::Limits)
                                    .value();
        const std::array steps{first.Step(0), last.Step(1)};
        const auto plan = comp::SequencePlan::Create(definition, steps).value();
        const auto absent = plan.Execute(f.Inputs, seq::Policy);
        Require(absent && seq::HasAnswer(absent->Arguments(), 1),
                "Optional absence routed as absence");

        const std::array fanout{comp::SConnectionSpec{seq::Input, seq::FirstIn},
                                comp::SConnectionSpec{seq::Input, seq::SecondIn},
                                comp::SConnectionSpec{seq::SecondOut, seq::Output}};
        const auto independent =
            comp::CompositionDefinition::Create(f.Interface.View, f.Nodes, fanout, fixture::Limits)
                .value();
        const std::array reverse{f.Second.Step(1), f.First.Step(0)};
        const auto ordered = comp::SequencePlan::Create(independent, reverse).value();
        const auto result = ordered.Execute(f.Inputs, seq::Policy);
        Require(result && seq::HasAnswer(result->Arguments(), 40), "Explicit order and fan-out");
    }
} // namespace

int main()
{
    try
    {
        TestArithmetic();
        TestOwnership();
        TestOptionalAndFanout();
        std::cout << "Sequence composition: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
