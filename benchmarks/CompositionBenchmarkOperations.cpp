#include "CompositionBenchmarkOperations.hpp"

#include <string_view>

namespace ue::benchmarks::composition
{
    namespace comp = ue::composition;

    SChain::SChain(std::size_t count, contract::ContractView operation)
    {
        Names.reserve(count);
        Nodes.reserve(count);
        Connections.reserve(count + 1);

        for (std::size_t i = 0; i < count; ++i)
        {
            Names.push_back("node_" + std::to_string(i));
        }

        for (std::size_t i = 0; i < count; ++i)
        {
            Nodes.push_back({Names[i], operation});
            const comp::SPortReference source =
                i == 0 ? comp::SPortReference{comp::EPortRole::CompositionInput, "", "input"}
                       : comp::SPortReference{comp::EPortRole::NodeOutput, Names[i - 1], "output"};
            Connections.push_back({source, {comp::EPortRole::NodeInput, Names[i], "input"}});
        }

        if (count != 0)
        {
            Connections.push_back({{comp::EPortRole::NodeOutput, Names.back(), "output"},
                                   {comp::EPortRole::CompositionOutput, "", "output"}});
        }
    }

    // Specialized reference for the known chain topology and fixed exact contracts.
    // Unlike the general definition, it does not own a graph or validate arbitrary DAGs.
    bool CheckReference(const SChain& chain, contract::ContractView interface,
                        contract::ContractView operation) noexcept
    {
        const auto size = chain.Names.size();

        if (size == 0 || size > 256 || chain.Nodes.size() != size ||
            chain.Connections.size() != size + 1)
        {
            return false;
        }

        const auto exact = [](contract::ContractView left, contract::ContractView right)
        {
            return &left.Signature() == &right.Signature() &&
                   left.Conditions() == right.Conditions() &&
                   left.Declarations() == right.Declarations();
        };

        const auto valid = [](contract::ContractView view)
        {
            return view.CheckAssociations() && view.Signature().Inputs().size() == 1 &&
                   view.Signature().Outputs().size() == 1 && view.Declarations() != nullptr &&
                   view.Declarations()->Coverage().Effects ==
                       contract::EDeclarationCoverage::Complete &&
                   view.Declarations()->Coverage().Authority ==
                       contract::EDeclarationCoverage::Complete &&
                   view.Declarations()->Properties().empty() &&
                   view.Signature().Inputs()[0].Name() == "input" &&
                   view.Signature().Outputs()[0].Name() == "output" &&
                   view.Signature().Inputs()[0].IsRequired() &&
                   view.Signature().Outputs()[0].IsRequired();
        };

        if (!valid(interface) || !valid(operation) ||
            interface.Signature().Inputs()[0].Representation() !=
                operation.Signature().Inputs()[0].Representation() ||
            operation.Signature().Outputs()[0].Representation() !=
                operation.Signature().Inputs()[0].Representation() ||
            operation.Signature().Outputs()[0].Representation() !=
                interface.Signature().Outputs()[0].Representation())
        {
            return false;
        }

        for (std::size_t i = 0; i < size; ++i)
        {
            const auto& edge = chain.Connections[i];

            if (chain.Nodes[i].Name != chain.Names[i] ||
                !exact(chain.Nodes[i].Contract, operation) ||
                edge.Target.Role != comp::EPortRole::NodeInput ||
                edge.Target.Node != chain.Names[i] || edge.Target.Port != "input" ||
                (i == 0 && (edge.Source.Role != comp::EPortRole::CompositionInput ||
                            !edge.Source.Node.empty() || edge.Source.Port != "input")) ||
                (i != 0 &&
                 (edge.Source.Role != comp::EPortRole::NodeOutput ||
                  edge.Source.Node != chain.Names[i - 1] || edge.Source.Port != "output")))
            {
                return false;
            }
        }

        const auto& last = chain.Connections.back();
        return last.Source.Role == comp::EPortRole::NodeOutput &&
               last.Source.Node == chain.Names.back() && last.Source.Port == "output" &&
               last.Target.Role == comp::EPortRole::CompositionOutput && last.Target.Node.empty() &&
               last.Target.Port == "output";
    }

    bool CheckDefinition(const SChain& chain, contract::ContractView interface)
    {
        const auto definition = comp::CompositionDefinition::Create(
            interface, chain.Nodes, chain.Connections, examples::composition::Limits);

        return definition && definition->Nodes().size() == chain.Nodes.size() &&
               definition->Connections().size() == chain.Connections.size();
    }
} // namespace ue::benchmarks::composition
