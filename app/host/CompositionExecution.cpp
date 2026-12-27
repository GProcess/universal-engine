#include "CompositionExecution.hpp"

#include <algorithm>
#include <new>
#include <utility>

namespace ue::host
{
    namespace
    {
        namespace comp = composition;
        using Binding = contributions::ContributionBinding;
        using Inputs = contract::ArgumentSequenceView;

        const auto Invalid = std::make_error_code(std::errc::invalid_argument);
        const auto Denied = std::make_error_code(std::errc::permission_denied);
        const auto Incompatible = std::make_error_code(std::errc::operation_not_supported);
        const auto TooLarge = std::make_error_code(std::errc::value_too_large);
        const auto TimedOut = std::make_error_code(std::errc::timed_out);

        bool Same(contract::ContractView a, contract::ContractView b) noexcept
        {
            return &a.Signature() == &b.Signature() && a.Conditions() == b.Conditions() &&
                   a.Declarations() == b.Declarations();
        }

        TResult<contributions::ContributionDescriptor> Descriptor(contract::ContractView view)
        {
            const auto& contract = view.Signature().Descriptor();
            auto id = information::ContributionId::Parse(contract.Id().Text());
            auto kind = information::ContributionKindId::Parse("ue.host.composed");
            if (!id || !kind)
                return std::unexpected(Invalid);
            return contributions::ContributionDescriptor::Create(std::move(*id),
                                                                  contract.Version(),
                                                                  std::move(*kind));
        }

        TResult<void> Compare(information::ValueView state, Inputs inputs,
                              invocation::InvocationOutputWriter& writer)
        {
            const auto* predicate = state.TryGet<SPredicateState>();
            if (!predicate || !predicate->Boolean || inputs.size() != 1 ||
                inputs.front().Name != "input")
                return std::unexpected(Invalid);
            const auto* input = inputs.front().Value.NativeView().TryGet<std::uint64_t>();
            if (!input)
                return std::unexpected(Invalid);
            const auto comparison = predicate->Predicate;
            bool result = false;
            switch (comparison.Comparison)
            {
            case EComparison::Equal:
                result = *input == comparison.Constant;
                break;
            case EComparison::LessThan:
                result = *input < comparison.Constant;
                break;
            default:
                return std::unexpected(Invalid);
            }
            auto output = information::SemanticValue::Bind(
                *predicate->Boolean, information::Value::Make<bool>(result));
            if (!output)
                return std::unexpected(output.error());
            return writer.Add("condition", std::move(*output));
        }

        TResult<void> AdmitPredicate(const Binding& binding,
                                     const invocation::InvocationEndpoint& endpoint, Inputs,
                                     contract::SArgumentValidationPolicy)
        {
            return endpoint.CheckBinding(binding);
        }

        // Verify the exact selected publication identity and facets again.
        // Never allow a protected endpoint to carry captured authority.
        TResult<void> CheckLeaf(const SExecutionLeaf& leaf, const SSelectedLeaf& selected)
        {
            if (!selected.Selected.Module || !selected.Selected.Offer ||
                leaf.Definition != selected.Definition || leaf.Step.Node != selected.Node)
                return std::unexpected(Invalid);
            const auto& binding = leaf.Step.Binding.get();
            if (const auto checked = binding.CheckAssociations(); !checked)
                return checked;
            const auto contribution = binding.Contribution();
            const auto& descriptor = contribution.Descriptor();
            const auto& offer = *selected.Selected.Offer;
            const auto offered = contribution.Contract();
            if (descriptor.Id() != offer.Id ||
                !information::VersionsEqual(descriptor.Version(), offer.Version) ||
                descriptor.Kind() != offer.Kind ||
                descriptor.Origin() != selected.Selected.Module->Declaration.Id() ||
                !offered || !Same(*offered, offer.Contract) ||
                !Same(binding.RequestedContract(), offer.Contract))
                return std::unexpected(Incompatible);
            const auto* protectedEndpoint =
                std::get_if<comp::SProtectedSequenceEndpoint>(&leaf.Step.Endpoint);
            const auto profile = contract::detail::ClassifyScalarProfile(offer.Contract);
            if ((profile == contract::detail::EScalarProfile::ProtectedScalar) !=
                    (protectedEndpoint != nullptr) ||
                (protectedEndpoint && !protectedEndpoint->Authority.empty()))
                return std::unexpected(Denied);
            return {};
        }
    } // namespace

    class ExecutionCompiler final
    {
    public:
        ExecutionCompiler(const SCompositionPlan& plan, const SCompiledStructure& structure,
                          const SPlanSelection& selection, std::span<const SExecutionLeaf> leaves,
                          SCompositionPolicies policies, const SDeadline* deadline)
            : Plan_(plan), Structure_(structure), Selection_(selection), Leaves_(leaves),
              Policies_(policies), Deadline_(deadline)
        {
        }

        TResult<std::unique_ptr<ExecutableComposition>> Run()
        {
            if (!Policies_.Sequence.Admit || !Policies_.Control.Admit || !Policies_.Composed.Admit)
                return std::unexpected(Denied);
            if (Plan_.Definitions.empty() || Plan_.Definitions.size() > MaximumDefinitions ||
                Structure_.Entry >= Plan_.Definitions.size() ||
                Structure_.Owners.size() != Plan_.Definitions.size() ||
                Leaves_.size() != Selection_.Leaves.size() || Leaves_.size() > MaximumPlanNodes)
                return std::unexpected(Invalid);
            for (const auto& selected : Selection_.Leaves)
            {
                const auto matches = [&](const SExecutionLeaf& leaf)
                {
                    return leaf.Definition == selected.Definition &&
                           leaf.Step.Node == selected.Node;
                };
                if (std::ranges::count_if(Leaves_, matches) != 1)
                    return std::unexpected(Invalid);
                if (const auto checked = CheckLeaf(*std::ranges::find_if(Leaves_, matches),
                                                   selected);
                    !checked)
                    return std::unexpected(checked.error());
            }
            Result_ = std::make_unique<ExecutableComposition>();
            Result_->Policies_ = Policies_;
            Result_->Owners_.reserve(Plan_.Definitions.size());
            if (const auto built = Build(Structure_.Entry, 1); !built)
                return std::unexpected(built.error());
            if (Result_->Owners_.size() != Plan_.Definitions.size())
                return std::unexpected(Invalid);
            if (Expired())
                return std::unexpected(TimedOut);
            Result_->Root_ = Result_->Definitions_[Structure_.Entry];
            return std::move(Result_);
        }

    private:
        bool Expired() const noexcept
        {
            return Deadline_ && Deadline_->Expired();
        }

        std::optional<std::size_t> Find(std::string_view name) const noexcept
        {
            for (std::size_t index = 0; index < Plan_.Definitions.size(); ++index)
                if (Plan_.Definitions[index].Name == name)
                    return index;
            return {};
        }

        TResult<void> Publish(SExecutableDefinition& owner, contract::ContractView view)
        {
            auto descriptor = Descriptor(view);
            if (!descriptor)
                return std::unexpected(descriptor.error());
            owner.Descriptor.emplace(std::move(*descriptor));
            auto contribution = contributions::ContributionView::Create(*owner.Descriptor, view);
            if (!contribution)
                return std::unexpected(contribution.error());
            owner.View.emplace(*contribution);
            auto binding = Binding::Create(view, *contribution);
            if (!binding)
                return std::unexpected(binding.error());
            owner.Binding.emplace(*binding);
            return {};
        }

        TResult<void> Build(std::size_t index, std::size_t depth)
        {
            if (Expired())
                return std::unexpected(TimedOut);
            if (depth > MaximumExpansionDepth)
                return std::unexpected(TooLarge);
            if (Result_->Definitions_[index])
                return {};
            if (Active_[index])
                return std::unexpected(Invalid);
            const auto* structure = Structure_.Definitions[index];
            if (!structure || !structure->Interface || !structure->Interface->View)
                return std::unexpected(Invalid);
            Active_[index] = true;
            auto owner = std::make_unique<SExecutableDefinition>();
            if (const auto published = Publish(*owner, *structure->Interface->View); !published)
                return published;
            const auto& definition = Plan_.Definitions[index];
            TResult<void> built;
            switch (definition.Kind)
            {
            case EPlanKind::Sequence:
                built = BuildSequence(index, *structure, *owner);
                break;
            case EPlanKind::Graph:
                built = BuildGraph(index, depth, *structure, *owner);
                break;
            case EPlanKind::Conditional:
            case EPlanKind::Repetition:
                built = BuildControl(index, depth, *structure, *owner);
                break;
            default:
                return std::unexpected(Invalid);
            }
            if (!built)
                return built;
            Result_->Owners_.push_back(std::move(owner));
            Result_->Definitions_[index] = Result_->Owners_.back().get();
            Active_[index] = false;
            return {};
        }

        TResult<void> BuildSequence(std::size_t index, const SCompiledDefinition& structure,
                                    SExecutableDefinition& owner)
        {
            if (!structure.Graph)
                return std::unexpected(Invalid);
            std::vector<comp::SSequenceStep> steps;
            const auto& definition = Plan_.Definitions[index];
            steps.reserve(definition.Nodes.size());
            for (std::size_t node = 0; node < definition.Nodes.size(); ++node)
            {
                const auto found = std::ranges::find_if(Leaves_, [&](const SExecutionLeaf& leaf)
                                                       {
                                                           return leaf.Definition == index &&
                                                                  leaf.Step.Node == node;
                                                       });
                if (found == Leaves_.end())
                    return std::unexpected(Invalid);
                steps.push_back(found->Step);
            }
            auto sequence = comp::SequencePlan::Create(*structure.Graph, steps);
            if (!sequence)
                return std::unexpected(sequence.error());
            owner.Sequence.emplace(std::move(*sequence));
            if (structure.StateGraph)
            {
                auto state = comp::SequencePlan::Create(*structure.StateGraph, steps);
                if (!state)
                    return std::unexpected(state.error());
                owner.StateSequence.emplace(std::move(*state));
            }
            owner.Endpoint.emplace(comp::SComposedEndpoint{
                *owner.View, comp::SComposedSequence{*owner.Sequence, Policies_.Sequence}});
            return {};
        }

        TResult<void> BuildGraph(std::size_t index, std::size_t depth,
                                 const SCompiledDefinition& structure,
                                 SExecutableDefinition& owner)
        {
            if (!structure.Graph)
                return std::unexpected(Invalid);
            const auto& nodes = Plan_.Definitions[index].Nodes;
            owner.Steps.reserve(nodes.size());
            for (std::size_t node = 0; node < nodes.size(); ++node)
            {
                const auto child = Find(nodes[node].Definition);
                if (!child)
                    return std::unexpected(Invalid);
                if (const auto built = Build(*child, depth + 1); !built)
                    return built;
                const auto& selected = *Result_->Definitions_[*child];
                if (const auto checked = structure.Graph->CheckBinding(node, *selected.Binding);
                    !checked)
                    return checked;
                owner.Steps.push_back(
                    {node, *selected.Binding, *selected.Endpoint, Policies_.Composed});
            }
            owner.Endpoint.emplace(comp::SComposedEndpoint{
                *owner.View, comp::SComposedGraph{*structure.Graph, owner.Steps}});
            return {};
        }

        TResult<void> BuildPredicate(const SPlanDefinition& definition,
                                     const SCompiledDefinition& structure,
                                     SExecutableDefinition& owner)
        {
            if (!structure.PredicateGraph || !structure.PredicateInterface ||
                !structure.PredicateInterface->View || !Structure_.Boolean)
                return std::unexpected(Invalid);
            const auto view = *structure.PredicateInterface->View;
            auto descriptor = Descriptor(view);
            if (!descriptor)
                return std::unexpected(descriptor.error());
            owner.PredicateDescriptor.emplace(std::move(*descriptor));
            const auto contribution =
                contributions::ContributionView::Create(*owner.PredicateDescriptor, view);
            if (!contribution)
                return std::unexpected(contribution.error());
            auto binding = Binding::Create(view, *contribution);
            if (!binding)
                return std::unexpected(binding.error());
            owner.PredicateBinding.emplace(*binding);
            owner.PredicateState = {definition.Predicate, Structure_.Boolean.get()};
            auto endpoint = invocation::InvocationEndpoint::Create(
                *contribution, Compare, information::ValueView::Borrow(owner.PredicateState));
            if (!endpoint)
                return std::unexpected(endpoint.error());
            owner.PredicateEndpoint.emplace(*endpoint);
            const std::array steps{comp::SSequenceStep{
                0, *owner.PredicateBinding,
                comp::SNativeSequenceEndpoint{
                    *owner.PredicateEndpoint,
                    {AdmitPredicate, nullptr, Policies_.Sequence.Arguments}}}};
            auto sequence = comp::SequencePlan::Create(*structure.PredicateGraph, steps);
            if (!sequence)
                return std::unexpected(sequence.error());
            owner.PredicateSequence.emplace(std::move(*sequence));
            return {};
        }

        TResult<void> BuildControl(std::size_t index, std::size_t depth,
                                   const SCompiledDefinition& structure,
                                   SExecutableDefinition& owner)
        {
            const auto& definition = Plan_.Definitions[index];
            const auto first = Find(definition.First);
            const auto second = Find(definition.Second);
            if (!first || !second)
                return std::unexpected(Invalid);
            for (const auto child : {*first, *second})
            {
                if (Plan_.Definitions[child].Kind != EPlanKind::Sequence)
                    return std::unexpected(Invalid);
                if (const auto built = Build(child, depth + 1); !built)
                    return built;
            }
            if (const auto built = BuildPredicate(definition, structure, owner); !built)
                return built;
            const auto& a = *Result_->Definitions_[*first];
            const auto& b = *Result_->Definitions_[*second];
            const auto repeating = definition.Kind == EPlanKind::Repetition;
            const auto& firstPlan = repeating ? a.StateSequence : a.Sequence;
            if (!firstPlan || !b.Sequence)
                return std::unexpected(Invalid);
            const comp::SControlChild predicate{*owner.PredicateSequence, Policies_.Sequence};
            const comp::SControlChild whenTrue{*firstPlan, Policies_.Sequence};
            const comp::SControlChild whenFalse{*b.Sequence, Policies_.Sequence};
            const auto view = *structure.Interface->View;
            const auto& boolean = *Structure_.Boolean;
            auto control =
                repeating
                    ? comp::ControlPlan::CreateRepetition(
                          view, predicate, whenTrue, whenFalse, boolean,
                          {definition.MaxIterations, MaximumLeafInvocations})
                    : comp::ControlPlan::CreateConditional(
                          view, predicate, whenTrue, whenFalse, boolean, MaximumLeafInvocations);
            if (!control)
                return std::unexpected(control.error());
            owner.Control.emplace(std::move(*control));
            owner.Endpoint.emplace(comp::SComposedEndpoint{
                *owner.View, comp::SComposedControl{*owner.Control, Policies_.Control}});
            return {};
        }

        const SCompositionPlan& Plan_;
        const SCompiledStructure& Structure_;
        const SPlanSelection& Selection_;
        std::span<const SExecutionLeaf> Leaves_;
        SCompositionPolicies Policies_;
        const SDeadline* Deadline_;
        std::unique_ptr<ExecutableComposition> Result_;
        std::array<bool, MaximumDefinitions> Active_{};
    };

    std::expected<void, composition::SRecursiveFailure>
    ExecutableComposition::Validate(std::span<const composition::ComposedScope> scopes) const
    {
        if (!Root_)
            return std::unexpected(composition::SRecursiveFailure{
                composition::ERecursivePhase::Preflight, Invalid, {}, 0, {}});
        return composition::RecursiveExecution::Validate(*Root_->Binding, *Root_->Endpoint,
                                                         Policies_.Composed, scopes, Limits);
    }

    composition::RecursiveResult
    ExecutableComposition::Execute(contract::ArgumentSequenceView inputs,
                                   std::span<const composition::ComposedScope> scopes,
                                   composition::SSequenceControl control) const
    {
        if (!Root_)
            return std::unexpected(composition::SRecursiveFailure{
                composition::ERecursivePhase::Preflight, Invalid, {}, 0, {}});
        return composition::RecursiveExecution::Execute(*Root_->Binding, *Root_->Endpoint, inputs,
                                                        Policies_.Composed, scopes, Limits,
                                                        control);
    }

    TResult<std::unique_ptr<ExecutableComposition>>
    CompileExecutableComposition(const SCompositionPlan& plan,
                                 const SCompiledStructure& structure,
                                 const SPlanSelection& selection,
                                 std::span<const SExecutionLeaf> leaves,
                                 SCompositionPolicies policies,
                                 const SDeadline* deadline) noexcept
    {
        try
        {
            return ExecutionCompiler{plan, structure, selection, leaves, policies, deadline}.Run();
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }
    }
} // namespace ue::host
