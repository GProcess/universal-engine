#pragma once

// Paired local M07 reference and declarative executable adapter.
// Both use the same prepared structural graphs, exact scalar representation,
// bindings, policies, input and bounded repetition. No native module loading,
// JSON parsing or platform timing guarantees are included in this measurement.
namespace
{
    TResult<void> CompareForProbe(ValueView state, ArgumentSequenceView inputs,
                                 InvocationOutputWriter& writer)
    {
        const auto* predicate = state.TryGet<host::SPredicateState>();
        const auto* value = inputs.size() == 1
                                ? inputs.front().Value.NativeView().TryGet<std::uint64_t>()
                                : nullptr;
        if (!predicate || !value || !predicate->Boolean)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        auto result = SemanticValue::Bind(
            *predicate->Boolean, Value::Make<bool>(*value < predicate->Predicate.Constant));
        if (!result)
            return std::unexpected(result.error());
        return writer.Add("condition", std::move(*result));
    }

    void ProbeComposition(const host::SProfile& profile, const Definitions& definitions)
    {
        namespace comp = ue::composition;
        const auto plan = Take(host::ParseCompositionPlan(
            R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
            R"("entry":"root","definitions":[{"name":"inc","kind":"sequence","nodes":[)"
            R"({"name":"step","contribution":{"id":"demo.scalar","version":"1.0.0"},)"
            R"("contract":{"id":"demo.scalar_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}}],)"
            R"("outputs":{"output":{"node":"step","output":"output"}}},)"
            R"({"name":"root","kind":"repetition","max_iterations":2,)"
            R"("predicate":{"input":"input","op":"less_than",)"
            R"("constant":{"type":"uint64","value":"42"}},)"
            R"("body":{"definition":"inc","inputs":{"input":"input"},)"
            R"("outputs":{"input":"output"}},)"
            R"("finalizer":{"definition":"inc","inputs":{"input":"input"},)"
            R"("outputs":{"output":"output"}}}]})"));
        const auto selection = Take(host::SelectCompositionPlan(profile, plan, 4));
        const auto structure = Take(host::CompileCompositionStructure(plan, selection));
        const auto& selected = selection.Leaves.front().Selected;
        const auto& offer = *selected.Offer;
        const auto descriptor = Take(ContributionDescriptor::Create(
            offer.Id, offer.Version, offer.Kind, selected.Module->Declaration.Id()));
        const auto view = Take(ContributionView::Create(descriptor, offer.Contract));
        const auto binding = Take(ContributionBinding::Create(offer.Contract, view));
        std::size_t calls = 0;
        const SCompositionProbe state{&definitions.Rep, &calls};
        const auto endpoint =
            Take(InvocationEndpoint::Create(view, Increment, ValueView::Borrow(state)));
        const std::array steps{
            comp::SSequenceStep{0, binding, comp::SNativeSequenceEndpoint{endpoint, InvokePolicy}}};
        const std::array leaves{host::SExecutionLeaf{0, steps.front()}};
        constexpr host::SCompositionPolicies policies{{AdmitSequence, nullptr, {true}},
                                                      {AdmitControl, nullptr, {true}},
                                                      {AdmitComposed, nullptr, {true}}};
        const std::uint64_t initial = 40;
        const auto inputs = Inputs(definitions, initial);
        const auto deadline = host::SDeadline{host::Clock::time_point::max()};
        const auto check = [&](const comp::RecursiveResult& result)
        {
            Check(result && result->CompletedInvocations() == 6 && calls == 3);
            const auto output = result->Arguments();
            Check(output.size() == 1 && output.front().Name == "output");
            const auto* scalar = output.front().Value.NativeView().TryGet<std::uint64_t>();
            Check(scalar && *scalar == 43);
        };
        const auto direct = [&]()
        {
            const auto* sequence = structure->Definitions[0];
            const auto* root = structure->Definitions[1];
            if (!sequence || !root || !structure->Boolean)
            {
                Check(false);
                return;
            }
            const auto body = Take(comp::SequencePlan::Create(*sequence->StateGraph, steps));
            const auto finalizer = Take(comp::SequencePlan::Create(*sequence->Graph, steps));
            const auto predicateView = *root->PredicateInterface->View;
            const auto rootView = *root->Interface->View;
            const auto describe = [](ContractView contract)
            {
                const auto& id = contract.Signature().Descriptor();
                return Take(ContributionDescriptor::Create(
                    Take(ContributionId::Parse(id.Id().Text())), id.Version(),
                    Take(ContributionKindId::Parse("ue.host.composed"))));
            };
            const auto predicateDescriptor = describe(predicateView);
            const auto predicateContribution =
                Take(ContributionView::Create(predicateDescriptor, predicateView));
            const auto predicateBinding =
                Take(ContributionBinding::Create(predicateView, predicateContribution));
            const host::SPredicateState predicateState{plan.Definitions[1].Predicate,
                                                       structure->Boolean.get()};
            const auto predicateEndpoint = Take(InvocationEndpoint::Create(
                predicateContribution, CompareForProbe, ValueView::Borrow(predicateState)));
            const std::array predicateSteps{comp::SSequenceStep{
                0, predicateBinding,
                comp::SNativeSequenceEndpoint{predicateEndpoint, InvokePolicy}}};
            const auto predicate =
                Take(comp::SequencePlan::Create(*root->PredicateGraph, predicateSteps));
            const auto control = Take(comp::ControlPlan::CreateRepetition(
                rootView, {predicate, policies.Sequence}, {body, policies.Sequence},
                {finalizer, policies.Sequence}, *structure->Boolean,
                {2, host::MaximumLeafInvocations}));
            const auto rootDescriptor = describe(rootView);
            const auto rootContribution = Take(ContributionView::Create(rootDescriptor, rootView));
            const auto rootBinding = Take(ContributionBinding::Create(rootView, rootContribution));
            const comp::SComposedEndpoint composed{
                rootContribution, comp::SComposedControl{control, policies.Control}};
            const std::array<authority::AuthorityScopeView, 1> empty{};
            const std::array scopes{
                comp::ComposedScope{comp::SControlScopes{empty, empty, empty}}};
            Check(comp::RecursiveExecution::Validate(
                rootBinding, composed, policies.Composed, scopes,
                {host::MaximumExpansionDepth, host::MaximumActivations,
                 host::MaximumLeafInvocations}));
            const auto result = comp::RecursiveExecution::Execute(
                rootBinding, composed, inputs, policies.Composed, scopes,
                {host::MaximumExpansionDepth, host::MaximumActivations,
                 host::MaximumLeafInvocations},
                {{}, deadline.End});
            check(result);
        };
        const auto adapter = [&]()
        {
            const auto executable =
                Take(host::CompileExecutableComposition(plan, *structure, selection, leaves,
                                                       policies, &deadline));
            const auto scopes = Take(host::IssueCompositionScopes(
                plan, selection, leaves, *executable, {}, deadline));
            std::size_t completedLeaves = 0;
            std::size_t iterations = 0;
            const auto result = executable->Execute(inputs, scopes->Views(), {{}, deadline.End},
                                                     &completedLeaves, &iterations);
            Check(completedLeaves == 3 && iterations == 2);
            check(result);
        };
        const auto operation = [&](bool reference)
        {
            calls = 0;
            if (reference)
                direct();
            else
                adapter();
        };
#if defined(UE_DISCOVERY_ALLOCATIONS)
        for (const bool reference : {true, false})
        {
            ue::benchmarks::SAllocationStats stats;
            {
                ue::benchmarks::AllocationScope scope(stats);
                operation(reference);
            }
            Check(stats.Allocations > 0 && stats.RequestedBytes > 0 &&
                  stats.Allocations == stats.Deallocations);
            std::cout << (reference ? "direct M07" : "declarative adapter")
                      << " setup+run C++ allocations=" << stats.Allocations
                      << " requested bytes=" << stats.RequestedBytes << '\n';
        }
#else
        operation(true);
        operation(false);
        std::array<std::array<std::int64_t, 15>, 2> samples{};
        for (std::size_t sample = 0; sample < samples[0].size(); ++sample)
            for (std::size_t offset = 0; offset < 2; ++offset)
            {
                const auto role = (sample + offset) % 2;
                const auto begin = host::Clock::now();
                operation(role == 0);
                samples[role][sample] = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    host::Clock::now() - begin).count();
            }
        for (std::size_t role = 0; role < samples.size(); ++role)
        {
            std::cout << (role == 0 ? "direct M07" : "declarative adapter") << " setup+run ns:";
            for (const auto sample : samples[role])
                std::cout << ' ' << sample;
            std::cout << '\n';
        }
#endif
    }
} // namespace
