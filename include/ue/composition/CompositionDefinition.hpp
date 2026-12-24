#pragma once

#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::composition
{
    enum class EPortRole
    {
        CompositionInput,
        CompositionOutput,
        NodeInput,
        NodeOutput
    };

    inline constexpr std::size_t NoNode = std::numeric_limits<std::size_t>::max();

    struct SCompositionLimits
    {
        std::size_t MaxNodes;
        std::size_t MaxConnections;
        std::size_t MaxPorts;
        std::size_t MaxIdentifierBytes;
        std::size_t MaxProperties;
    };

    struct SNodeSpec
    {
        std::string_view Name;
        contract::ContractView Contract;
    };

    struct SPortReference
    {
        EPortRole Role;
        std::string_view Node;
        std::string_view Port;
    };

    struct SConnectionSpec
    {
        SPortReference Source;
        SPortReference Target;
    };

    struct SCompositionNode
    {
        std::string Name;
        contract::ContractView Contract;
    };

    struct SResolvedPort
    {
        EPortRole Role;
        std::size_t Node;
        std::size_t Port;
    };

    struct SCompositionConnection
    {
        SResolvedPort Source;
        SResolvedPort Target;
    };

    // Owns structural names and resolved links; borrows stable exact contracts.
    // Structural validity alone establishes neither execution nor authority.
    class CompositionDefinition final
    {
    public:
        CompositionDefinition(const CompositionDefinition&) = delete;
        CompositionDefinition& operator=(const CompositionDefinition&) = delete;
        CompositionDefinition& operator=(CompositionDefinition&&) = delete;

        CompositionDefinition(CompositionDefinition&& other) noexcept
            : Interface_(other.Interface_), Nodes_(std::move(other.Nodes_)),
              Connections_(std::move(other.Connections_)),
              Valid_(std::exchange(other.Valid_, false))
        {
        }

        [[nodiscard]] static TResult<CompositionDefinition>
        Create(contract::ContractView interface, std::span<const SNodeSpec> nodes,
               std::span<const SConnectionSpec> connections, SCompositionLimits limits)
        {
            if (nodes.size() > limits.MaxNodes || connections.size() > limits.MaxConnections ||
                nodes.size() == NoNode)
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }

            // Charge all examined structural names and declaration identifiers,
            // including borrowed ones, before copying or expanding the structure.
            if (const auto checked = CheckContract(interface, limits); !checked)
            {
                return std::unexpected(checked.error());
            }

            for (std::size_t i = 0; i < nodes.size(); ++i)
            {
                const auto& node = nodes[i];

                if (!Charge(limits.MaxIdentifierBytes, node.Name.size()))
                {
                    return std::unexpected(std::make_error_code(std::errc::value_too_large));
                }

                if (!contract::detail::IsCanonicalInformationName(node.Name))
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (nodes[j].Name == node.Name)
                    {
                        return std::unexpected(make_error_code(EErrorCode::AlreadyExists));
                    }
                }

                if (const auto checked = CheckContract(node.Contract, limits); !checked)
                {
                    return std::unexpected(checked.error());
                }

                if (!Covers(*interface.Declarations(), *node.Contract.Declarations()))
                {
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }
            }

            for (const auto& connection : connections)
            {
                for (const auto& port : {connection.Source, connection.Target})
                {
                    if (!Charge(limits.MaxIdentifierBytes, port.Node.size()) ||
                        !Charge(limits.MaxIdentifierBytes, port.Port.size()))
                    {
                        return std::unexpected(std::make_error_code(std::errc::value_too_large));
                    }
                }
            }

            std::vector<std::size_t> offsets;
            offsets.reserve(nodes.size());
            std::size_t sinkCount = interface.Signature().Outputs().size();

            for (const auto& node : nodes)
            {
                offsets.push_back(sinkCount);
                // Sum is already bounded by the checked total port budget.
                sinkCount += node.Contract.Signature().Inputs().size();
            }

            std::vector<unsigned char> connected(sinkCount, 0);
            std::vector<std::size_t> indegree(nodes.size(), 0);
            std::vector<std::size_t> heads(nodes.size(), NoNode);
            std::vector<std::size_t> next(connections.size(), NoNode);
            std::vector<SCompositionConnection> links;
            links.reserve(connections.size());

            for (const auto& connection : connections)
            {
                const auto source = Resolve(interface, nodes, connection.Source, true);

                if (!source)
                {
                    return std::unexpected(source.error());
                }

                const auto target = Resolve(interface, nodes, connection.Target, false);

                if (!target)
                {
                    return std::unexpected(target.error());
                }

                const auto& from = Requirement(interface, nodes, *source);
                const auto& to = Requirement(interface, nodes, *target);

                if (from.Representation() != to.Representation() ||
                    (to.IsRequired() && !from.IsRequired()))
                {
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }

                const std::size_t sink =
                    target->Node == NoNode ? target->Port : offsets[target->Node] + target->Port;

                if (connected[sink] != 0)
                {
                    return std::unexpected(make_error_code(EErrorCode::AlreadyExists));
                }

                connected[sink] = 1;

                if (source->Node != NoNode && target->Node != NoNode)
                {
                    next[links.size()] = heads[source->Node];
                    heads[source->Node] = links.size();
                    ++indegree[target->Node];
                }

                links.push_back({*source, *target});
            }

            if (!AllRequiredConnected(interface.Signature().Outputs(), connected, 0))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            for (std::size_t i = 0; i < nodes.size(); ++i)
            {
                if (!AllRequiredConnected(nodes[i].Contract.Signature().Inputs(), connected,
                                          offsets[i]))
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }
            }

            // Kahn's algorithm checks cycles without recursive stack growth.
            // Its temporary order is not an execution or effect ordering policy.
            std::vector<std::size_t> ready;
            ready.reserve(nodes.size());

            for (std::size_t i = 0; i < nodes.size(); ++i)
            {
                if (indegree[i] == 0)
                {
                    ready.push_back(i);
                }
            }

            for (std::size_t i = 0; i < ready.size(); ++i)
            {
                for (std::size_t edge = heads[ready[i]]; edge != NoNode; edge = next[edge])
                {
                    const auto destination = links[edge].Target.Node;

                    if (--indegree[destination] == 0)
                    {
                        ready.push_back(destination);
                    }
                }
            }

            if (ready.size() != nodes.size())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            std::vector<SCompositionNode> owned;
            owned.reserve(nodes.size());

            for (const auto& node : nodes)
            {
                owned.push_back({std::string{node.Name}, node.Contract});
            }

            return CompositionDefinition{interface, std::move(owned), std::move(links)};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Valid_;
        }

        [[nodiscard]] std::optional<contract::ContractView> Interface() const noexcept
        {
            if (!Valid_)
            {
                return std::nullopt;
            }

            return Interface_;
        }

        [[nodiscard]] std::span<const SCompositionNode> Nodes() const& noexcept
        {
            if (!Valid_)
            {
                return {};
            }

            return Nodes_;
        }

        std::span<const SCompositionNode> Nodes() const&& = delete;

        [[nodiscard]] std::span<const SCompositionConnection> Connections() const& noexcept
        {
            if (!Valid_)
            {
                return {};
            }

            return Connections_;
        }

        std::span<const SCompositionConnection> Connections() const&& = delete;

        // Explicit selection only. This never resolves a catalog or admits behavior.
        [[nodiscard]] TResult<void>
        CheckBinding(std::size_t node,
                     const contributions::ContributionBinding& binding) const noexcept
        {
            if (!Valid_)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (node >= Nodes_.size())
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }

            const auto requested = binding.RequestedContract();
            const auto expected = Nodes_[node].Contract;

            if (&requested.Signature() != &expected.Signature() ||
                requested.Conditions() != expected.Conditions() ||
                requested.Declarations() != expected.Declarations())
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            return binding.CheckAssociations();
        }

    private:
        friend class ControlPlan;

        [[nodiscard]] static bool Charge(std::size_t& remaining, std::size_t count) noexcept
        {
            if (count > remaining)
            {
                return false;
            }

            remaining -= count;
            return true;
        }

        [[nodiscard]] static TResult<void> CheckContract(contract::ContractView view,
                                                         SCompositionLimits& remaining) noexcept
        {
            if (const auto checked = view.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            const auto& signature = view.Signature();
            const auto* declarations = view.Declarations();

            if (declarations == nullptr ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            if (!Charge(remaining.MaxPorts, signature.Inputs().size()) ||
                !Charge(remaining.MaxPorts, signature.Outputs().size()) ||
                !Charge(remaining.MaxProperties, declarations->Properties().size()) ||
                !Charge(remaining.MaxIdentifierBytes, signature.Descriptor().Id().Text().size()))
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }

            for (const auto requirements : {signature.Inputs(), signature.Outputs()})
            {
                for (const auto& requirement : requirements)
                {
                    if (!requirement.HasValue() || !requirement.Representation()->HasValue())
                    {
                        return std::unexpected(make_error_code(EErrorCode::InvalidState));
                    }

                    if (!Charge(remaining.MaxIdentifierBytes, requirement.Name().size()))
                    {
                        return std::unexpected(std::make_error_code(std::errc::value_too_large));
                    }
                }
            }

            for (const auto& property : declarations->Properties())
            {
                if (!property.HasValue())
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }

                if (!Charge(remaining.MaxIdentifierBytes, property.Id().Text().size()))
                {
                    return std::unexpected(std::make_error_code(std::errc::value_too_large));
                }
            }

            return {};
        }

        [[nodiscard]] static unsigned int
        Strength(contract::EPropertyRequirement requirement) noexcept
        {
            using contract::EPropertyRequirement;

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

        [[nodiscard]] static bool Covers(const contract::ContractDeclarations& composite,
                                         const contract::ContractDeclarations& child) noexcept
        {
            for (const auto& property : child.Properties())
            {
                if (property.Kind() == contract::EContractPropertyKind::Guarantee)
                {
                    continue;
                }

                const auto* declared = composite.Find(property.Kind(), property.Id());
                const auto required = Strength(property.Requirement());

                if (declared == nullptr ||
                    (Strength(declared->Requirement()) & required) != required)
                {
                    return false;
                }
            }

            return true;
        }

        [[nodiscard]] static TResult<SResolvedPort> Resolve(contract::ContractView interface,
                                                            std::span<const SNodeSpec> nodes,
                                                            SPortReference reference,
                                                            bool source) noexcept
        {
            const bool outer = reference.Role == EPortRole::CompositionInput ||
                               reference.Role == EPortRole::CompositionOutput;
            const bool input = reference.Role == EPortRole::CompositionInput ||
                               reference.Role == EPortRole::NodeInput;

            if ((source && reference.Role != EPortRole::CompositionInput &&
                 reference.Role != EPortRole::NodeOutput) ||
                (!source && reference.Role != EPortRole::CompositionOutput &&
                 reference.Role != EPortRole::NodeInput) ||
                (outer && !reference.Node.empty()) ||
                (!outer && !contract::detail::IsCanonicalInformationName(reference.Node)) ||
                !contract::detail::IsCanonicalInformationName(reference.Port))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            std::size_t node = NoNode;
            const auto* signature = &interface.Signature();

            if (!outer)
            {
                for (std::size_t i = 0; i < nodes.size(); ++i)
                {
                    if (nodes[i].Name == reference.Node)
                    {
                        node = i;
                        signature = &nodes[i].Contract.Signature();
                        break;
                    }
                }

                if (node == NoNode)
                {
                    return std::unexpected(make_error_code(EErrorCode::NotFound));
                }
            }

            const auto requirements = input ? signature->Inputs() : signature->Outputs();

            for (std::size_t i = 0; i < requirements.size(); ++i)
            {
                if (requirements[i].Name() == reference.Port)
                {
                    return SResolvedPort{reference.Role, node, i};
                }
            }

            return std::unexpected(make_error_code(EErrorCode::NotFound));
        }

        [[nodiscard]] static const contract::InformationRequirement&
        Requirement(contract::ContractView interface, std::span<const SNodeSpec> nodes,
                    SResolvedPort port) noexcept
        {
            const auto& signature =
                port.Node == NoNode ? interface.Signature() : nodes[port.Node].Contract.Signature();
            const bool input =
                port.Role == EPortRole::CompositionInput || port.Role == EPortRole::NodeInput;

            return (input ? signature.Inputs() : signature.Outputs())[port.Port];
        }

        [[nodiscard]] static bool
        AllRequiredConnected(std::span<const contract::InformationRequirement> requirements,
                             std::span<const unsigned char> connected, std::size_t offset) noexcept
        {
            for (std::size_t i = 0; i < requirements.size(); ++i)
            {
                if (requirements[i].IsRequired() && connected[offset + i] == 0)
                {
                    return false;
                }
            }

            return true;
        }

        CompositionDefinition(contract::ContractView interface, std::vector<SCompositionNode> nodes,
                              std::vector<SCompositionConnection> connections) noexcept
            : Interface_(interface), Nodes_(std::move(nodes)), Connections_(std::move(connections))
        {
        }

        contract::ContractView Interface_;
        std::vector<SCompositionNode> Nodes_;
        std::vector<SCompositionConnection> Connections_;
        bool Valid_ = true;
    };
} // namespace ue::composition
