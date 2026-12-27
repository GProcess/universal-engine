#pragma once

#include "CompositionStructure.hpp"

#include <ue/composition/RecursiveExecution.hpp>

namespace ue::host
{
    // One exact live binding and endpoint per declared sequence node.
    // The provider must keep the actual publication lease and all endpoint
    // state alive, including through destruction of dependent results.
    struct SExecutionLeaf
    {
        std::size_t Definition;
        composition::SSequenceStep Step;
    };

    [[nodiscard]] TResult<void> CheckExecutionLeaf(const SExecutionLeaf& leaf,
                                                   const SSelectedLeaf& selected);

    struct SCompositionPolicies
    {
        composition::SSequencePolicy Sequence;
        composition::SControlPolicy Control;
        composition::SComposedPolicy Composed;
    };

    struct SPredicateState
    {
        SPlanPredicate Predicate;
        const information::NativeRepresentation* Boolean;
    };

    // Stable private owners for synthetic composite associations. No grants
    // are stored here. Explicit scopes are supplied for each execution.
    struct SExecutableDefinition
    {
        std::optional<contributions::ContributionDescriptor> Descriptor;
        std::optional<contributions::ContributionView> View;
        std::optional<contributions::ContributionBinding> Binding;
        std::optional<composition::SequencePlan> Sequence;
        std::optional<composition::SequencePlan> StateSequence;
        SPredicateState PredicateState{};
        std::optional<contributions::ContributionDescriptor> PredicateDescriptor;
        std::optional<contributions::ContributionBinding> PredicateBinding;
        std::optional<invocation::InvocationEndpoint> PredicateEndpoint;
        std::optional<composition::SequencePlan> PredicateSequence;
        std::optional<composition::ControlPlan> Control;
        std::vector<composition::SComposedStep> Steps;
        std::optional<composition::SComposedEndpoint> Endpoint;
    };

    class ExecutableComposition final
    {
    public:
        ExecutableComposition() = default;
        ExecutableComposition(const ExecutableComposition&) = delete;
        ExecutableComposition& operator=(const ExecutableComposition&) = delete;
        ~ExecutableComposition()
        {
            while (!Owners_.empty())
                Owners_.pop_back();
        }

        [[nodiscard]] std::expected<void, composition::SRecursiveFailure>
        Validate(std::span<const composition::ComposedScope> scopes) const;

        [[nodiscard]] composition::RecursiveResult
        Execute(contract::ArgumentSequenceView inputs,
                std::span<const composition::ComposedScope> scopes,
                composition::SSequenceControl control = {}, std::size_t* leaves = nullptr,
                std::size_t* iterations = nullptr) const;

    private:
        friend class ExecutionCompiler;
        static constexpr composition::SRecursiveLimits Limits{
            MaximumExpansionDepth, MaximumActivations, MaximumLeafInvocations};

        SCompositionPolicies Policies_{};
        std::vector<std::unique_ptr<SExecutableDefinition>> Owners_;
        std::array<const SExecutableDefinition*, MaximumDefinitions> Definitions_{};
        const SExecutableDefinition* Root_ = nullptr;
    };

    // Construct the existing M07 executable shapes without invoking any
    // callbacks. All borrowed structures, leaf bindings and endpoint owners
    // must outlive the executable and its results. The caller must pass
    // explicit depth-first per-occurrence scopes to Validate and Execute.
    [[nodiscard]] TResult<std::unique_ptr<ExecutableComposition>> CompileExecutableComposition(
        const SCompositionPlan& plan, const SCompiledStructure& structure,
        const SPlanSelection& selection, std::span<const SExecutionLeaf> leaves,
        SCompositionPolicies policies, const SDeadline* deadline = nullptr) noexcept;
} // namespace ue::host
