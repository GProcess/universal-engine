#pragma once

#include "SequenceFixture.hpp"

#include <ue/composition/ControlPlan.hpp>

#include <array>
#include <functional>
#include <stop_token>
#include <string_view>

namespace ue::examples::control
{
    namespace comp = ue::composition;
    namespace seq = ue::examples::sequence;
    namespace information = ue::information;

    struct SNumber
    {
        SNumber(int value, unsigned int* destroyed = nullptr,
                const SNumber* previous = nullptr) noexcept
            : Value(value), Destroyed(destroyed), Previous(previous)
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
        const SNumber* Previous;
    };

    template <typename T> information::NativeRepresentation Representation(std::string_view id)
    {
        const auto semantic = information::SemanticTypeDescriptor::Create(
                                  information::SemanticTypeId::Parse(id).value(), {1, 0, 0})
                                  .value();
        return information::NativeRepresentation::Create<T>(
                   information::RepresentationDescriptor::Create(
                       information::RepresentationId::Parse(id).value(), {1, 0, 0}, semantic)
                       .value())
            .value();
    }

    struct SContract
    {
        SContract(std::string_view id, const information::NativeRepresentation& input,
                  const information::NativeRepresentation& output, std::string_view outputName)
            : Signature(contract::ContractSignature::Create(
                            contract::ContractDescriptor::Create(
                                information::ContractId::Parse(id).value(), {1, 0, 0})
                                .value(),
                            {contract::InformationRequirement::Create(
                                 "state", input, contract::EInformationPresence::Required)
                                 .value()},
                            {contract::InformationRequirement::Create(
                                 outputName, output, contract::EInformationPresence::Required)
                                 .value()})
                            .value()),
              Declarations(contract::ContractDeclarations::Create(Signature.Descriptor(), {},
                                                                  seq::fixture::Complete)
                               .value()),
              View(contract::ContractView::Create(Signature,
                                                  {.Declarations = std::cref(Declarations)})
                       .value())
        {
        }

        contract::ContractSignature Signature;
        contract::ContractDeclarations Declarations;
        contract::ContractView View;
    };

    enum class EOperation
    {
        Predicate,
        Increment,
        Finalize,
        Double
    };

    struct SState
    {
        const information::NativeRepresentation* Representation;
        EOperation Operation;
        int Target = 3;
        unsigned int Calls = 0;
        unsigned int* Destroyed = nullptr;
        bool Fail = false;
        std::stop_source* Stop = nullptr;
    };

    inline TResult<void> Execute(information::ValueView value,
                                 contract::ArgumentSequenceView inputs,
                                 invocation::InvocationOutputWriter& writer)
    {
        const auto* state = value.TryGet<SState*>();
        const auto* number =
            inputs.empty() ? nullptr : inputs.front().Value.NativeView().TryGet<SNumber>();
        if (state == nullptr || *state == nullptr || number == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        auto& current = **state;
        ++current.Calls;
        if (current.Fail)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }
        if (current.Stop != nullptr)
        {
            current.Stop->request_stop();
        }
        if (current.Operation == EOperation::Predicate)
        {
            auto owned = information::SemanticValue::Bind(
                *current.Representation,
                information::Value::Make<bool>(number->Value < current.Target));
            return writer.Add("condition", std::move(owned.value()));
        }

        const long long n = number->Value;
        const auto next = current.Operation == EOperation::Increment ? n + 1
                          : current.Operation == EOperation::Double  ? n * 2
                                                                     : n;
        if (next > std::numeric_limits<int>::max() || next < std::numeric_limits<int>::min())
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }
        auto owned = information::SemanticValue::Bind(
            *current.Representation,
            information::Value::Make<SNumber>(static_cast<int>(next), current.Destroyed, number));
        return writer.Add(current.Operation == EOperation::Increment ? "state" : "result",
                          std::move(owned.value()));
    }

    struct SChild
    {
        SChild(std::string_view id, const SContract& contract,
               const information::NativeRepresentation& output, EOperation operation,
               std::string_view outputName)
            : Descriptor(contributions::ContributionDescriptor::Create(
                             information::ContributionId::Parse(id).value(), {1, 0, 0},
                             information::ContributionKindId::Parse("example.native").value())
                             .value()),
              Contribution(
                  contributions::ContributionView::Create(Descriptor, contract.View).value()),
              Binding(
                  contributions::ContributionBinding::Create(contract.View, Contribution).value()),
              State{&output, operation},
              Endpoint(invocation::InvocationEndpoint::Create(
                           Contribution, Execute, information::ValueView::Borrow(StatePointer))
                           .value()),
              Graph(MakeGraph(contract.View, outputName)), Plan(MakePlan())
        {
        }

        SChild(const SChild&) = delete;
        SChild& operator=(const SChild&) = delete;

        [[nodiscard]] comp::SControlChild Child() const&
        {
            return {Plan, seq::Policy};
        }

        comp::SControlChild Child() const&& = delete;

        static comp::CompositionDefinition MakeGraph(contract::ContractView view,
                                                     std::string_view outputName)
        {
            const std::array nodes{comp::SNodeSpec{"operation", view}};
            const std::array links{
                comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "state"},
                                      {comp::EPortRole::NodeInput, "operation", "state"}},
                comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "operation", outputName},
                                      {comp::EPortRole::CompositionOutput, "", outputName}}};
            return comp::CompositionDefinition::Create(view, nodes, links, seq::fixture::Limits)
                .value();
        }

        comp::SequencePlan MakePlan() const
        {
            const std::array steps{comp::SSequenceStep{
                0, Binding, comp::SNativeSequenceEndpoint{Endpoint, {.Admit = seq::AdmitNode}}}};
            return comp::SequencePlan::Create(Graph, steps).value();
        }

        contributions::ContributionDescriptor Descriptor;
        contributions::ContributionView Contribution;
        contributions::ContributionBinding Binding;
        SState State;
        SState* StatePointer = &State;
        invocation::InvocationEndpoint Endpoint;
        comp::CompositionDefinition Graph;
        comp::SequencePlan Plan;
    };

    inline TResult<void> Admit(contract::ContractView, contract::ArgumentSequenceView)
    {
        return {};
    }

    inline constexpr comp::SControlPolicy Policy{.Admit = Admit};

    struct SFixture
    {
        information::NativeRepresentation Number =
            Representation<SNumber>("example.control.number");
        information::NativeRepresentation Boolean = Representation<bool>("example.control.boolean");
        SContract PredicateContract{"example.control.predicate", Number, Boolean, "condition"};
        SContract BodyContract{"example.control.body", Number, Number, "state"};
        SContract ResultContract{"example.control.result", Number, Number, "result"};
        SChild Predicate{"example.control.test", PredicateContract, Boolean, EOperation::Predicate,
                         "condition"};
        SChild Body{"example.control.increment", BodyContract, Number, EOperation::Increment,
                    "state"};
        SChild Finalizer{"example.control.finalize", ResultContract, Number, EOperation::Finalize,
                         "result"};
        SChild Alternative{"example.control.double", ResultContract, Number, EOperation::Double,
                           "result"};
        SNumber Initial{0};
        std::array<contract::SNamedArgument, 1> Inputs{contract::SNamedArgument{
            "state",
            information::SemanticValueView::Bind(Number, information::ValueView::Borrow(Initial))
                .value()}};
        comp::ControlPlan Conditional =
            comp::ControlPlan::CreateConditional(ResultContract.View, Predicate.Child(),
                                                 Finalizer.Child(), Alternative.Child(), Boolean, 2)
                .value();
        comp::ControlPlan Repetition =
            comp::ControlPlan::CreateRepetition(ResultContract.View, Predicate.Child(),
                                                Body.Child(), Finalizer.Child(), Boolean, {3, 8})
                .value();
    };

    inline const SNumber* Answer(contract::ArgumentSequenceView outputs)
    {
        return outputs.size() == 1 && outputs.front().Name == "result"
                   ? outputs.front().Value.NativeView().TryGet<SNumber>()
                   : nullptr;
    }
} // namespace ue::examples::control
