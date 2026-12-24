#pragma once

#include "CompositionFixture.hpp"

#include <ue/composition/SequencePlan.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>

#include <array>
#include <limits>
#include <stop_token>
#include <string_view>

namespace ue::examples::sequence
{
    namespace comp = ue::composition;
    namespace fixture = ue::examples::composition;

    inline TResult<void> Admit(const comp::CompositionDefinition&, contract::ArgumentSequenceView)
    {
        return {};
    }

    inline TResult<void> AdmitNode(const contributions::ContributionBinding&,
                                   const invocation::InvocationEndpoint&,
                                   contract::ArgumentSequenceView,
                                   contract::SArgumentValidationPolicy)
    {
        return {};
    }

    inline TResult<void> DenyNode(const contributions::ContributionBinding&,
                                  const invocation::InvocationEndpoint&,
                                  contract::ArgumentSequenceView,
                                  contract::SArgumentValidationPolicy)
    {
        return std::unexpected(std::make_error_code(std::errc::permission_denied));
    }

    enum class EMode
    {
        Normal,
        Fail,
        NoOutput
    };

    struct SState
    {
        const information::NativeRepresentation* Representation;
        bool Double;
        EMode Mode = EMode::Normal;
        unsigned int* Calls = nullptr;
        std::stop_source* Stop = nullptr;
    };

    inline TResult<void> Arithmetic(information::ValueView value,
                                    contract::ArgumentSequenceView inputs,
                                    invocation::InvocationOutputWriter& writer)
    {
        const auto* state = value.TryGet<SState>();

        if (state == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (state->Calls != nullptr)
        {
            ++*state->Calls;
        }

        if (state->Stop != nullptr)
        {
            state->Stop->request_stop();
        }

        if (state->Mode == EMode::Fail)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        if (state->Mode == EMode::NoOutput)
        {
            return {};
        }

        const int* input = inputs.empty() ? nullptr : inputs[0].Value.NativeView().TryGet<int>();
        const long long n = input == nullptr ? 0 : *input;
        const auto result = state->Double ? n * 2 : n + 1;

        if (result > std::numeric_limits<int>::max() || result < std::numeric_limits<int>::min())
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        // Value::Make deliberately creates a noncloneable owned native value.
        auto owned = information::SemanticValue::Bind(
            *state->Representation, information::Value::Make<int>(static_cast<int>(result)));

        if (!owned)
        {
            return std::unexpected(owned.error());
        }

        return writer.Add("output", std::move(*owned));
    }

    struct SOperation
    {
        SOperation(std::string_view id, const fixture::SContract& contract,
                   const information::NativeRepresentation& representation, bool twice)
            : Descriptor(contributions::ContributionDescriptor::Create(
                             information::ContributionId::Parse(id).value(), {1, 0, 0},
                             information::ContributionKindId::Parse("example.native").value())
                             .value()),
              Contribution(
                  contributions::ContributionView::Create(Descriptor, contract.View).value()),
              Binding(
                  contributions::ContributionBinding::Create(contract.View, Contribution).value()),
              State{&representation, twice},
              Endpoint(invocation::InvocationEndpoint::Create(Contribution, Arithmetic,
                                                              information::ValueView::Borrow(State))
                           .value())
        {
        }

        SOperation(const SOperation&) = delete;
        SOperation& operator=(const SOperation&) = delete;

        [[nodiscard]] comp::SSequenceStep Step(std::size_t node) const&
        {
            return {node, Binding, comp::SNativeSequenceEndpoint{Endpoint, {.Admit = AdmitNode}}};
        }

        comp::SSequenceStep Step(std::size_t) const&& = delete;

        contributions::ContributionDescriptor Descriptor;
        contributions::ContributionView Contribution;
        contributions::ContributionBinding Binding;
        SState State;
        invocation::InvocationEndpoint Endpoint;
    };

    inline constexpr comp::SPortReference Input{comp::EPortRole::CompositionInput, "", "input"};
    inline constexpr comp::SPortReference Output{comp::EPortRole::CompositionOutput, "", "output"};
    inline constexpr comp::SPortReference FirstIn{comp::EPortRole::NodeInput, "first", "input"};
    inline constexpr comp::SPortReference FirstOut{comp::EPortRole::NodeOutput, "first", "output"};
    inline constexpr comp::SPortReference SecondIn{comp::EPortRole::NodeInput, "second", "input"};
    inline constexpr comp::SPortReference SecondOut{comp::EPortRole::NodeOutput, "second",
                                                    "output"};

    inline constexpr std::array Chain{comp::SConnectionSpec{Input, FirstIn},
                                      comp::SConnectionSpec{FirstOut, SecondIn},
                                      comp::SConnectionSpec{SecondOut, Output}};

    struct SArithmeticFixture
    {
        information::NativeRepresentation Representation = fixture::MakeRepresentation();
        fixture::SContract Interface{"example.sequence", Representation};
        fixture::SContract Contract{"example.arithmetic", Representation};
        SOperation First{"example.increment", Contract, Representation, false};
        SOperation Second{"example.double", Contract, Representation, true};
        std::array<comp::SNodeSpec, 2> Nodes{{{"first", Contract.View}, {"second", Contract.View}}};
        comp::CompositionDefinition Definition =
            comp::CompositionDefinition::Create(Interface.View, Nodes, Chain, fixture::Limits)
                .value();
        std::array<comp::SSequenceStep, 2> Steps{First.Step(0), Second.Step(1)};
        comp::SequencePlan Plan = comp::SequencePlan::Create(Definition, Steps).value();
        int InputValue = 20;
        std::array<contract::SNamedArgument, 1> Inputs{contract::SNamedArgument{
            "input", information::SemanticValueView::Bind(
                         Representation, information::ValueView::Borrow(InputValue))
                         .value()}};
    };

    inline bool HasAnswer(contract::ArgumentSequenceView outputs, int answer)
    {
        return outputs.size() == 1 && outputs[0].Name == "output" &&
               outputs[0].Value.NativeView().TryGet<int>() != nullptr &&
               *outputs[0].Value.NativeView().TryGet<int>() == answer;
    }

    inline constexpr comp::SSequencePolicy Policy{.Admit = Admit};
} // namespace ue::examples::sequence
