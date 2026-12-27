#include "CompositionStructure.hpp"

#include <algorithm>
#include <new>
#include <utility>

namespace ue::host
{
    namespace
    {
        namespace comp = composition;
        using contract::ContractView;
        using contract::EContractPropertyKind;
        using contract::EPropertyRequirement;
        using information::NativeRepresentation;

        const auto Invalid = std::make_error_code(std::errc::invalid_argument);
        const auto TooLarge = std::make_error_code(std::errc::value_too_large);
        const auto TimedOut = std::make_error_code(std::errc::timed_out);

        // Only effects and authority requirements are propagated. Child
        // guarantees are not automatically guarantees of the composition.
        struct SProperty
        {
            const contract::ContractProperty* Property;
            EPropertyRequirement Requirement;
        };

        unsigned int Strength(EPropertyRequirement requirement) noexcept
        {
            switch (requirement)
            {
            case EPropertyRequirement::Descriptive:
                return 0;
            case EPropertyRequirement::RequireSupport:
                return 1;
            case EPropertyRequirement::RequireVerification:
                return 3;
            case EPropertyRequirement::RequireEnforcement:
                return 5;
            case EPropertyRequirement::RequireVerificationAndEnforcement:
                return 7;
            }
            return 0;
        }

        EPropertyRequirement Join(EPropertyRequirement a, EPropertyRequirement b) noexcept
        {
            const auto strength = Strength(a) | Strength(b);
            if (strength == 7)
                return EPropertyRequirement::RequireVerificationAndEnforcement;
            if (strength == 5)
                return EPropertyRequirement::RequireEnforcement;
            if (strength == 3)
                return EPropertyRequirement::RequireVerification;
            if (strength == 1)
                return EPropertyRequirement::RequireSupport;
            return EPropertyRequirement::Descriptive;
        }

        TResult<std::vector<contract::ContractProperty>>
        Properties(std::span<const ContractView> children)
        {
            std::vector<SProperty> properties;
            std::size_t occurrences = MaximumPlanProperties;
            for (const auto view : children)
            {
                if (!view.CheckAssociations() || !view.Declarations())
                    return std::unexpected(Invalid);
                const auto declared = view.Declarations()->Properties();
                if (declared.size() > occurrences)
                    return std::unexpected(TooLarge);
                occurrences -= declared.size();
                for (const auto& property : declared)
                {
                    if (property.Kind() == EContractPropertyKind::Guarantee)
                        continue;
                    const auto found =
                        std::ranges::find_if(properties,
                                             [&](const SProperty& entry)
                                             {
                                                 return entry.Property->Kind() == property.Kind() &&
                                                        entry.Property->Id() == property.Id();
                                             });
                    if (found == properties.end())
                        properties.push_back({&property, property.Requirement()});
                    else
                        found->Requirement = Join(found->Requirement, property.Requirement());
                }
            }
            std::vector<contract::ContractProperty> result;
            result.reserve(properties.size());
            for (const auto& entry : properties)
            {
                auto property = contract::ContractProperty::Create(
                    entry.Property->Id(), entry.Property->Kind(), entry.Requirement);
                if (!property)
                    return std::unexpected(property.error());
                result.push_back(std::move(*property));
            }
            return result;
        }

        TResult<std::unique_ptr<SCompiledContract>> Contract(std::string_view id, SVersion version,
                                                             const NativeRepresentation& input,
                                                             const NativeRepresentation& output,
                                                             std::string_view outputName,
                                                             std::span<const ContractView> children)
        {
            auto properties = Properties(children);
            if (!properties)
                return std::unexpected(properties.error());
            auto identity = information::ContractId::Parse(id);
            if (!identity)
                return std::unexpected(identity.error());
            auto descriptor = contract::ContractDescriptor::Create(std::move(*identity), version);
            if (!descriptor)
                return std::unexpected(descriptor.error());
            auto in = contract::InformationRequirement::Create(
                "input", std::cref(input), contract::EInformationPresence::Required);
            auto out = contract::InformationRequirement::Create(
                outputName, std::cref(output), contract::EInformationPresence::Required);
            if (!in || !out)
                return std::unexpected(!in ? in.error() : out.error());
            std::vector<contract::InformationRequirement> inputs;
            std::vector<contract::InformationRequirement> outputs;
            inputs.push_back(std::move(*in));
            outputs.push_back(std::move(*out));
            auto signature = contract::ContractSignature::Create(
                std::move(*descriptor), std::move(inputs), std::move(outputs));
            if (!signature)
                return std::unexpected(signature.error());
            auto owner = std::make_unique<SCompiledContract>(std::move(*signature));
            constexpr contract::SContractDeclarationCoverage coverage{
                contract::EDeclarationCoverage::Complete, contract::EDeclarationCoverage::Complete};
            auto declarations = contract::ContractDeclarations::Create(
                std::cref(owner->Signature.Descriptor()), std::move(*properties), coverage);
            if (!declarations)
                return std::unexpected(declarations.error());
            owner->Declarations.emplace(std::move(*declarations));
            auto view = ContractView::Create(owner->Signature,
                                             {.Declarations = std::cref(*owner->Declarations)});
            if (!view)
                return std::unexpected(view.error());
            owner->View.emplace(*view);
            return owner;
        }

        TResult<void> ValidateBoolean(const bool&)
        {
            return {};
        }

        TResult<NativeRepresentation> Boolean()
        {
            auto semanticId = information::SemanticTypeId::Parse("ue.host.boolean");
            auto representationId = information::RepresentationId::Parse("ue.host.boolean");
            if (!semanticId || !representationId)
                return std::unexpected(Invalid);
            auto semantic =
                information::SemanticTypeDescriptor::Create(std::move(*semanticId), {1, 0, 0});
            if (!semantic)
                return std::unexpected(semantic.error());
            auto descriptor = information::RepresentationDescriptor::Create(
                std::move(*representationId), {1, 0, 0}, *semantic);
            if (!descriptor)
                return std::unexpected(descriptor.error());
            return NativeRepresentation::CreateValidated<bool, ValidateBoolean>(
                std::move(*descriptor));
        }

        constexpr comp::SCompositionLimits Limits{MaximumPlanNodes, MaximumPlanConnections,
                                                  MaximumPlanPorts, MaximumPlanIdentifierBytes,
                                                  MaximumPlanProperties};

        // The parser bounds declared node/connection counts. Charge actual
        // canonical contract occurrences, including private generated variants,
        // across the retained structure before graph construction.
        class Budget final
        {
        public:
            bool Contract(ContractView view) noexcept
            {
                const auto& signature = view.Signature();
                const auto properties = view.Declarations()->Properties();
                if (!Charge(Ports_, signature.Inputs().size()) ||
                    !Charge(Ports_, signature.Outputs().size()) ||
                    !Charge(Properties_, properties.size()) ||
                    !Charge(Identifiers_, signature.Descriptor().Id().Text().size()))
                    return false;
                for (const auto requirements : {signature.Inputs(), signature.Outputs()})
                    for (const auto& requirement : requirements)
                        if (!Charge(Identifiers_, requirement.Name().size()))
                            return false;
                for (const auto& property : properties)
                    if (!Charge(Identifiers_, property.Id().Text().size()))
                        return false;
                return true;
            }

            bool Graph(ContractView view, std::span<const comp::SNodeSpec> nodes,
                       std::span<const comp::SConnectionSpec> connections) noexcept
            {
                if (!Contract(view))
                    return false;
                for (const auto& node : nodes)
                    if (!Charge(Identifiers_, node.Name.size()) || !Contract(node.Contract))
                        return false;
                for (const auto& connection : connections)
                    for (const auto& port : {connection.Source, connection.Target})
                        if (!Charge(Identifiers_, port.Node.size()) ||
                            !Charge(Identifiers_, port.Port.size()))
                            return false;
                return true;
            }

        private:
            static bool Charge(std::size_t& remaining, std::size_t count) noexcept
            {
                if (count > remaining)
                    return false;
                remaining -= count;
                return true;
            }

            std::size_t Ports_ = MaximumPlanPorts;
            std::size_t Properties_ = MaximumPlanProperties;
            std::size_t Identifiers_ = MaximumPlanIdentifierBytes;
        };

        comp::SPortReference Source(const SPlanSource& source) noexcept
        {
            if (source.Node.empty())
                return {comp::EPortRole::CompositionInput, "", "input"};
            return {comp::EPortRole::NodeOutput, source.Node, "output"};
        }

        class Compiler final
        {
        public:
            Compiler(const SCompositionPlan& plan, const SPlanSelection& selection,
                     const SDeadline* deadline)
                : Plan_(plan), Selection_(selection), Deadline_(deadline)
            {
            }

            TResult<std::unique_ptr<SCompiledStructure>> Run()
            {
                if (!Selection_.Representation || Plan_.Definitions.empty() ||
                    Plan_.Definitions.size() > MaximumDefinitions)
                    return std::unexpected(Invalid);
                const auto entry = Find(Plan_.Entry);
                if (!entry)
                    return std::unexpected(Invalid);
                Result_ = std::make_unique<SCompiledStructure>();
                Result_->Owners.reserve(Plan_.Definitions.size());
                Result_->Entry = *entry;
                if (const auto built = Build(*entry, 1); !built)
                    return std::unexpected(built.error());
                if (Result_->Owners.size() != Plan_.Definitions.size())
                    return std::unexpected(Invalid);
                if (Expired())
                    return std::unexpected(TimedOut);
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

            std::string Id(std::size_t index, std::string_view variant) const
            {
                std::string id = "ue.host.plan.";
                id += Plan_.Id.Text();
                id += '.';
                id += Plan_.Definitions[index].Name;
                id += '.';
                id += variant;
                return id;
            }

            TResult<void> Build(std::size_t index, std::size_t depth)
            {
                if (Expired())
                    return std::unexpected(TimedOut);
                if (depth > MaximumExpansionDepth)
                    return std::unexpected(TooLarge);
                if (Result_->Definitions[index])
                    return {};
                if (Active_[index])
                    return std::unexpected(Invalid);
                Active_[index] = true;
                auto owner = std::make_unique<SCompiledDefinition>();
                const auto& definition = Plan_.Definitions[index];
                TResult<void> built;
                if (definition.Kind == EPlanKind::Sequence || definition.Kind == EPlanKind::Graph)
                    built = BuildGraph(index, depth, *owner);
                else
                    built = BuildControl(index, depth, *owner);
                if (!built)
                    return built;
                Result_->Owners.push_back(std::move(owner));
                Result_->Definitions[index] = Result_->Owners.back().get();
                Active_[index] = false;
                return {};
            }

            TResult<void> BuildGraph(std::size_t index, std::size_t depth,
                                     SCompiledDefinition& owner)
            {
                const auto& definition = Plan_.Definitions[index];
                const auto& rep = *Selection_.Representation;
                std::vector<ContractView> views;
                std::vector<comp::SNodeSpec> nodes;
                std::vector<comp::SConnectionSpec> links;
                views.reserve(definition.Nodes.size());
                nodes.reserve(definition.Nodes.size());
                links.reserve(definition.Nodes.size() + 1);
                for (std::size_t node = 0; node < definition.Nodes.size(); ++node)
                {
                    const auto& declared = definition.Nodes[node];
                    if (definition.Kind == EPlanKind::Sequence)
                    {
                        const auto found = std::ranges::find_if(
                            Selection_.Leaves, [&](const SSelectedLeaf& selected)
                            { return selected.Definition == index && selected.Node == node; });
                        if (found == Selection_.Leaves.end() || !found->Selected.Offer)
                            return std::unexpected(Invalid);
                        views.push_back(found->Selected.Offer->Contract);
                    }
                    else
                    {
                        const auto child = Find(declared.Definition);
                        if (!child)
                            return std::unexpected(Invalid);
                        if (const auto built = Build(*child, depth + 1); !built)
                            return built;
                        views.push_back(*Result_->Definitions[*child]->Interface->View);
                    }
                    nodes.push_back({declared.Name, views.back()});
                    links.push_back({Source(declared.Input),
                                     {comp::EPortRole::NodeInput, declared.Name, "input"}});
                }
                links.push_back({Source(definition.Output),
                                 {comp::EPortRole::CompositionOutput, "", "output"}});
                auto interface =
                    Contract(Id(index, "result"), Plan_.Version, rep, rep, "output", views);
                if (!interface)
                    return std::unexpected(interface.error());
                owner.Interface = std::move(*interface);
                const auto view = *owner.Interface->View;
                if (!Budget_.Graph(view, nodes, links))
                    return std::unexpected(TooLarge);
                auto graph = comp::CompositionDefinition::Create(view, nodes, links, Limits);
                if (!graph)
                    return std::unexpected(graph.error());
                owner.Graph.emplace(std::move(*graph));

                if (definition.Kind == EPlanKind::Sequence &&
                    std::ranges::any_of(Plan_.Definitions,
                                        [&](const SPlanDefinition& parent)
                                        {
                                            return parent.Kind == EPlanKind::Repetition &&
                                                   parent.First == definition.Name;
                                        }))
                {
                    auto state =
                        Contract(Id(index, "state"), Plan_.Version, rep, rep, "input", views);
                    if (!state)
                        return std::unexpected(state.error());
                    owner.StateInterface = std::move(*state);
                    links.back().Target.Port = "input";
                    const auto stateView = *owner.StateInterface->View;
                    if (!Budget_.Graph(stateView, nodes, links))
                        return std::unexpected(TooLarge);
                    auto stateGraph =
                        comp::CompositionDefinition::Create(stateView, nodes, links, Limits);
                    if (!stateGraph)
                        return std::unexpected(stateGraph.error());
                    owner.StateGraph.emplace(std::move(*stateGraph));
                }
                return {};
            }

            TResult<void> BuildControl(std::size_t index, std::size_t depth,
                                       SCompiledDefinition& owner)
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
                const auto& rep = *Selection_.Representation;
                if (!Result_->Boolean)
                {
                    auto boolean = Boolean();
                    if (!boolean)
                        return std::unexpected(boolean.error());
                    Result_->Boolean = std::make_unique<NativeRepresentation>(std::move(*boolean));
                }
                const auto* a = Result_->Definitions[*first];
                const auto* b = Result_->Definitions[*second];
                const auto* firstContract = definition.Kind == EPlanKind::Repetition
                                                ? a->StateInterface.get()
                                                : a->Interface.get();
                if (!firstContract)
                    return std::unexpected(Invalid);
                const std::array children{*firstContract->View, *b->Interface->View};
                auto interface =
                    Contract(Id(index, "result"), Plan_.Version, rep, rep, "output", children);
                if (!interface)
                    return std::unexpected(interface.error());
                owner.Interface = std::move(*interface);
                auto predicate = Contract(Id(index, "predicate"), Plan_.Version, rep,
                                          *Result_->Boolean, "condition", {});
                if (!predicate)
                    return std::unexpected(predicate.error());
                owner.PredicateInterface = std::move(*predicate);
                const auto pred = *owner.PredicateInterface->View;
                const std::array nodes{comp::SNodeSpec{"predicate", pred}};
                const std::array links{
                    comp::SConnectionSpec{{comp::EPortRole::CompositionInput, "", "input"},
                                          {comp::EPortRole::NodeInput, "predicate", "input"}},
                    comp::SConnectionSpec{{comp::EPortRole::NodeOutput, "predicate", "condition"},
                                          {comp::EPortRole::CompositionOutput, "", "condition"}}};
                if (!Budget_.Contract(*owner.Interface->View) || !Budget_.Contract(children[0]) ||
                    !Budget_.Contract(children[1]) || !Budget_.Contract(pred) ||
                    !Budget_.Graph(pred, nodes, links))
                    return std::unexpected(TooLarge);
                auto graph = comp::CompositionDefinition::Create(pred, nodes, links, Limits);
                if (!graph)
                    return std::unexpected(graph.error());
                owner.PredicateGraph.emplace(std::move(*graph));
                return {};
            }

            const SCompositionPlan& Plan_;
            const SPlanSelection& Selection_;
            const SDeadline* Deadline_;
            std::unique_ptr<SCompiledStructure> Result_;
            std::array<bool, MaximumDefinitions> Active_{};
            Budget Budget_;
        };
    } // namespace

    TResult<std::unique_ptr<SCompiledStructure>>
    CompileCompositionStructure(const SCompositionPlan& plan, const SPlanSelection& selection,
                                const SDeadline* deadline) noexcept
    {
        try
        {
            return Compiler{plan, selection, deadline}.Run();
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
