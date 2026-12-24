#include "RecursiveFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace
{
    namespace rec = ue::examples::recursive;
    namespace comp = ue::composition;
    namespace ctrl = ue::examples::control;

    static_assert(!std::is_copy_constructible_v<comp::RecursiveOutputs>);
    static_assert(std::is_nothrow_move_constructible_v<comp::RecursiveOutputs>);

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void TestNested()
    {
        rec::SFixture f;
        Require(comp::RecursiveExecution::Validate(f.Root.Binding, f.RootEndpoint, rec::Policy,
                                                   f.Scopes, rec::SFixture::Limits)
                    .has_value(),
                "Validate before publication");
        Require(f.Control.Predicate.State.Calls == 0, "Validation has no behavior effects");
        ue::contributions::ContributionCatalog catalog;
        Require(
            catalog.Register(f.Root.View, ue::contributions::EContributionAvailability::Available)
                .has_value(),
            "Register composition");
        const auto discovered = catalog.Discover();
        Require(discovered && discovered->size() == 1, "Discover published endpoint");
        const ue::contributions::SResolutionRequirements requirements{
            f.Control.ResultContract.View};
        const auto found = ue::contributions::ResolveExplicit(
            catalog.Entries(), f.Root.Descriptor.Id(), f.Root.Descriptor.Version(), requirements);
        Require(found && &found->Contribution.Descriptor() == &f.Root.Descriptor,
                "Resolve exact contribution");
        const std::array duplicates{*found, *found};
        const auto ambiguous = ue::contributions::ResolveExplicit(
            duplicates, f.Root.Descriptor.Id(), f.Root.Descriptor.Version(), requirements);
        Require(!ambiguous && ambiguous.error() == ue::make_error_code(ue::EErrorCode::Ambiguous),
                "Refuse ambiguous exact resolution");
        const auto binding = ue::contributions::ContributionBinding::Create(
            f.Control.ResultContract.View, found->Contribution);
        Require(binding.has_value(), "Bind composition");
        unsigned int destroyed = 0;
        f.Control.Body.State.Destroyed = &destroyed;
        f.Control.Finalizer.State.Destroyed = &destroyed;
        {
            auto result =
                comp::RecursiveExecution::Execute(*binding, f.RootEndpoint, f.Control.Inputs,
                                                  rec::Policy, f.Scopes, rec::SFixture::Limits);
            Require(result && result->CompletedInvocations() == 8 && destroyed == 0,
                    "Nested repetition");
            auto moved = std::move(*result);
            const auto* number = ctrl::Answer(moved.Arguments());
            Require(number != nullptr && number->Value == 3 && result->Arguments().empty(),
                    "Moved nested result");
            Require(number->Previous != nullptr && number->Previous->Value == 3,
                    "Retained body state");
        }
        Require(destroyed == 4, "All nested owners released");
    }

    void TestReuse()
    {
        rec::SFixture f;
        const comp::SComposedEndpoint conditional{
            f.Leaf.View, comp::SComposedControl{f.Control.Conditional, ctrl::Policy}};
        for (const int initial : {2, 4})
        {
            f.Control.Initial.Value = initial;
            const auto result = comp::RecursiveExecution::Execute(
                f.Leaf.Binding, conditional, f.Control.Inputs, rec::Policy, f.Scopes, {1, 7, 3});
            Require(result && result->CompletedInvocations() == 2 &&
                        ctrl::Answer(result->Arguments())->Value == (initial == 2 ? 2 : 8),
                    "Standalone conditional contribution");
        }
        f.Control.Initial.Value = 0;
        rec::SPublished increment{"example.recursive.increment", f.Control.BodyContract.View};
        const comp::SComposedEndpoint leaf{
            increment.View,
            comp::SComposedSequence{f.Control.Body.Plan, ue::examples::sequence::Policy}};
        const auto state = f.Control.BodyContract.View;
        const std::array nodes{comp::SNodeSpec{"left", state}, comp::SNodeSpec{"right", state},
                               comp::SNodeSpec{"first", state}};
        const std::array links{
            comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "state"},
                                  {comp::EPortRole::NodeInput, "first", "state"}},
            comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "first", "state"},
                                  {comp::EPortRole::NodeInput, "left", "state"}},
            comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "first", "state"},
                                  {comp::EPortRole::NodeInput, "right", "state"}},
            comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "right", "state"},
                                  {comp::EPortRole::CompositionOutput, "", "result"}}};
        const auto graph =
            comp::CompositionDefinition::Create(f.Control.ResultContract.View, nodes, links,
                                                ue::examples::composition::Limits)
                .value();
        std::array steps{comp::SComposedStep{2, increment.Binding, leaf, rec::Policy},
                         comp::SComposedStep{0, increment.Binding, leaf, rec::Policy},
                         comp::SComposedStep{1, increment.Binding, leaf, rec::Policy}};
        const comp::SComposedEndpoint root{f.Root.View, comp::SComposedGraph{graph, steps}};
        const comp::SequenceAuthorityScopes empty{f.EmptyScope};
        const std::array<comp::ComposedScope, 3> scopes{empty, empty, empty};
        unsigned int destroyed = 0;
        f.Control.Body.State.Destroyed = &destroyed;
        {
            const auto result = comp::RecursiveExecution::Execute(
                f.Root.Binding, root, f.Control.Inputs, rec::Policy, scopes, {2, 7, 3});
            Require(result && result->CompletedInvocations() == 3 && destroyed == 0,
                    "Repeated sibling endpoint and fan-out");
            const auto* number = ctrl::Answer(result->Arguments());
            Require(number != nullptr && number->Value == 2 && number->Previous != nullptr &&
                        number->Previous->Value == 1 &&
                        number->Previous->Previous == &f.Control.Initial,
                    "Nested noncloneable owner chain");
        }
        Require(destroyed == 3, "All sibling owners released");
        std::swap(steps[0], steps[1]);
        Require(!comp::RecursiveExecution::Validate(f.Root.Binding, root, rec::Policy, scopes,
                                                    {2, 7, 3}),
                "Invalid explicit execution order refused");
    }

    void TestRefusals()
    {
        rec::SFixture f;
        const auto depth = f.Execute({2, 32, 8});
        Require(!depth && depth.error().Error == std::errc::value_too_large &&
                    depth.error().Path.size() == 2,
                "Depth bound");
        Require(!f.Execute({3, 4, 8}) && !f.Execute({3, 32, 7}),
                "Aggregate activation and invocation bounds");
        Require(!comp::RecursiveExecution::Execute(f.Leaf.Binding, f.RootEndpoint, f.Control.Inputs,
                                                   rec::Policy, f.Scopes, rec::SFixture::Limits),
                "Exact endpoint association");
        Require(!comp::RecursiveExecution::Execute(f.Root.Binding, f.RootEndpoint, f.Control.Inputs,
                                                   rec::Policy, {}, rec::SFixture::Limits),
                "Missing explicit scopes");
        Require(!f.Execute({comp::RecursiveExecution::MaxNativeDepth + 1, 32, 8}),
                "Native stack ceiling");
        Require(!comp::RecursiveExecution::Validate(f.Root.Binding, f.RootEndpoint, {}, f.Scopes,
                                                    rec::SFixture::Limits),
                "Composed admission must be explicit");
        f.RootSteps[0] = {0, f.Root.Binding, f.RootEndpoint, rec::Policy};
        const auto directCycle = f.Execute();
        Require(!directCycle && directCycle.error().Path.size() == 1,
                "Direct cycle before callbacks");
        f.RootSteps[0] = {0, f.Middle.Binding, f.MiddleEndpoint, rec::Policy};
        f.MiddleSteps[0] = {0, f.Root.Binding, f.RootEndpoint, rec::Policy};
        const auto cycle = f.Execute();
        Require(!cycle && cycle.error().Error == std::errc::invalid_argument &&
                    cycle.error().Path.size() == 2 && f.Control.Predicate.State.Calls == 0,
                "Indirect cycle before callbacks");
        f.MiddleSteps[0] = {0, f.Leaf.Binding, f.LeafEndpoint, rec::Policy};
        f.Control.Finalizer.State.Fail = true;
        const auto failure = f.Execute();
        Require(!failure && failure.error().Path.size() == 2 &&
                    failure.error().CompletedInvocations == 7 &&
                    std::get<comp::SControlFailure>(failure.error().Child).Phase ==
                        comp::EControlPhase::Finalizer,
                "Original nested failure and progress");
        f.Control.Finalizer.State.Fail = false;
        std::stop_source stop;
        f.Control.Body.State.Stop = &stop;
        const auto cancelled = f.Execute(rec::SFixture::Limits, {.Stop = stop.get_token()});
        Require(!cancelled && cancelled.error().Error == std::errc::operation_canceled &&
                    cancelled.error().CompletedInvocations == 2,
                "Shared cancellation");
        const auto expired =
            f.Execute(rec::SFixture::Limits, {.Deadline = ue::execution::Deadline::min()});
        Require(!expired && expired.error().Error == std::errc::timed_out &&
                    expired.error().CompletedInvocations == 0,
                "Shared deadline");
    }
} // namespace

int main()
{
    try
    {
        TestNested();
        TestReuse();
        TestRefusals();
        std::cout << "Recursive composition tests passed.\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
