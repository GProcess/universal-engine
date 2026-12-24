#pragma once

#include "ControlFixture.hpp"

#include <ue/composition/RecursiveExecution.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionResolution.hpp>

#include <array>
#include <string_view>

namespace ue::examples::recursive
{
    namespace comp = ue::composition;
    namespace ctrl = ue::examples::control;

    inline TResult<void> Admit(const contributions::ContributionBinding& binding,
                               const comp::SComposedEndpoint& endpoint,
                               contract::ArgumentSequenceView,
                               contract::SArgumentValidationPolicy)
    {
        if (&binding.Contribution().Descriptor() != &endpoint.Contribution.Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }
        return {};
    }

    inline constexpr comp::SComposedPolicy Policy{.Admit = Admit};

    struct SPublished
    {
        SPublished(std::string_view id, contract::ContractView view)
            : Descriptor(contributions::ContributionDescriptor::Create(
                             information::ContributionId::Parse(id).value(), {1, 0, 0},
                             information::ContributionKindId::Parse("example.composed").value())
                             .value()),
              View(contributions::ContributionView::Create(Descriptor, view).value()),
              Binding(contributions::ContributionBinding::Create(view, View).value())
        {
        }

        contributions::ContributionDescriptor Descriptor;
        contributions::ContributionView View;
        contributions::ContributionBinding Binding;
    };

    struct SFixture
    {
        ctrl::SFixture Control;
        SPublished Leaf{"example.recursive.leaf", Control.ResultContract.View};
        SPublished Middle{"example.recursive.middle", Control.ResultContract.View};
        SPublished Root{"example.recursive.root", Control.ResultContract.View};
        comp::SComposedEndpoint LeafEndpoint{
            Leaf.View, comp::SComposedControl{Control.Repetition, ctrl::Policy}};
        comp::CompositionDefinition Graph =
            ctrl::SChild::MakeGraph(Control.ResultContract.View, "result");
        std::array<comp::SComposedStep, 1> MiddleSteps{
            comp::SComposedStep{0, Leaf.Binding, LeafEndpoint, Policy}};
        comp::SComposedEndpoint MiddleEndpoint{Middle.View,
                                               comp::SComposedGraph{Graph, MiddleSteps}};
        std::array<comp::SComposedStep, 1> RootSteps{
            comp::SComposedStep{0, Middle.Binding, MiddleEndpoint, Policy}};
        comp::SComposedEndpoint RootEndpoint{Root.View, comp::SComposedGraph{Graph, RootSteps}};
        std::array<authority::AuthorityScopeView, 1> EmptyScope{};
        std::array<comp::ComposedScope, 1> Scopes{
            comp::SControlScopes{EmptyScope, EmptyScope, EmptyScope}};
        static constexpr comp::SRecursiveLimits Limits{3, 32, 8};

        SFixture() = default;
        SFixture(const SFixture&) = delete;
        SFixture& operator=(const SFixture&) = delete;

        [[nodiscard]] comp::RecursiveResult Execute(comp::SRecursiveLimits limits = Limits,
                                                    comp::SSequenceControl control = {}) const
        {
            return comp::RecursiveExecution::Execute(Root.Binding, RootEndpoint, Control.Inputs,
                                                     Policy, Scopes, limits, control);
        }
    };
} // namespace ue::examples::recursive
