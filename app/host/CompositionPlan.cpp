#include "CompositionPlan.hpp"

#include "Configuration.hpp"
#include "DocumentLexical.hpp"

#include <ue/contract/InformationRequirement.hpp>

// Same pinned vendor lexer and narrow MSVC disposition as Configuration.cpp.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4702)
#endif
#include <json.hpp>
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

#include <algorithm>
#include <array>
#include <expected>
#include <initializer_list>
#include <new>
#include <utility>

namespace ue::host
{
    namespace
    {
        using Json = nlohmann::json;

        // Validate bounds and duplicate decoded keys before constructing a
        // temporary DOM. Its objects cannot silently overwrite duplicate keys.
        class PlanSax final : public nlohmann::json_sax<Json>
        {
        public:
            bool null() override
            {
                return false;
            }
            bool boolean(bool) override
            {
                return false;
            }
            bool number_integer(number_integer_t) override
            {
                return false;
            }
            bool number_unsigned(number_unsigned_t) override
            {
                return Event();
            }
            bool number_float(number_float_t, const string_t&) override
            {
                return false;
            }
            bool string(string_t&) override
            {
                return Event();
            }
            bool binary(binary_t&) override
            {
                return false;
            }
            bool start_object(std::size_t) override
            {
                return Start();
            }
            bool start_array(std::size_t) override
            {
                return Start();
            }
            bool end_object() override
            {
                return End();
            }
            bool end_array() override
            {
                return End();
            }
            bool key(string_t& name) override
            {
                if (!Event() || Depth_ == 0 || name.size() > MaximumKeyBytes)
                    return false;
                auto& keys = Keys_[Depth_ - 1];
                if (std::ranges::find(keys, name) != keys.end())
                    return false;
                keys.push_back(name);
                return true;
            }
            bool parse_error(std::size_t, const std::string&,
                             const nlohmann::detail::exception&) override
            {
                return false;
            }
            bool Complete() const noexcept
            {
                return Depth_ == 0;
            }
            bool Limit() const noexcept
            {
                return Limited_;
            }

        private:
            bool Event() noexcept
            {
                if (++Events_ > MaximumPlanEvents)
                    Limited_ = true;
                return !Limited_;
            }
            bool Start() noexcept
            {
                if (!Event() || Depth_ == MaximumPlanDepth)
                {
                    Limited_ = true;
                    return false;
                }
                Keys_[Depth_++].clear();
                return true;
            }
            bool End() noexcept
            {
                if (!Event() || Depth_ == 0)
                    return false;
                Keys_[--Depth_].clear();
                return true;
            }

            std::array<std::vector<std::string>, MaximumPlanDepth> Keys_{};
            std::size_t Depth_ = 0;
            std::size_t Events_ = 0;
            bool Limited_ = false;
        };

        void Require(bool condition, std::errc error = std::errc::invalid_argument)
        {
            if (!condition)
                throw error;
        }

        void Charge(std::size_t& remaining, std::size_t amount)
        {
            Require(amount <= remaining, std::errc::value_too_large);
            remaining -= amount;
        }

        void Object(const Json& value, std::initializer_list<std::string_view> keys)
        {
            Require(value.is_object() && value.size() == keys.size());
            for (const auto key : keys)
                Require(value.contains(std::string{key}));
        }

        std::string_view Text(const Json& value)
        {
            Require(value.is_string());
            return value.get_ref<const Json::string_t&>();
        }

        void Exact(const Json& value, std::string_view expected)
        {
            Require(Text(value) == expected);
        }

        std::uint64_t Unsigned(const Json& value)
        {
            Require(value.is_number_unsigned());
            return value.get<std::uint64_t>();
        }

        struct SParseBudget
        {
            std::size_t Nodes = MaximumPlanNodes;
            std::size_t Connections = MaximumPlanConnections;
            std::size_t Ports = MaximumPlanPorts;
            std::size_t IdentifierBytes = MaximumPlanIdentifierBytes;
        };

        std::string Name(const Json& value, SParseBudget& budget)
        {
            const auto text = Text(value);
            Require(text.size() <= MaximumLocalNameBytes);
            Require(contract::detail::IsCanonicalInformationName(text));
            Charge(budget.IdentifierBytes, text.size());
            return std::string{text};
        }

        template <typename Id>
        void Selector(const Json& value, Id& id, SVersion& version, SParseBudget& budget)
        {
            Object(value, {"id", "version"});
            const auto text = Text(value.at("id"));
            Require(detail::Identifier(text, id));
            Charge(budget.IdentifierBytes, text.size());
            Require(detail::Version(Text(value.at("version")), version));
        }

        SPlanSource Source(const Json& value, SParseBudget& budget)
        {
            Charge(budget.Connections, 1);
            if (value.is_object() && value.contains("input"))
            {
                Object(value, {"input"});
                Exact(value.at("input"), "input");
                Charge(budget.IdentifierBytes, 5);
                return {};
            }
            Object(value, {"node", "output"});
            Exact(value.at("output"), "output");
            Charge(budget.IdentifierBytes, 6);
            return {Name(value.at("node"), budget)};
        }

        SPlanSource Port(const Json& value, const char* name, SParseBudget& budget)
        {
            Object(value, {name});
            Charge(budget.IdentifierBytes, std::string_view{name}.size());
            return Source(value.at(name), budget);
        }

        bool Available(const std::vector<SPlanNode>& nodes, const SPlanSource& source)
        {
            return source.Node.empty() ||
                   std::ranges::any_of(nodes, [&](const SPlanNode& node)
                                       { return node.Name == source.Node; });
        }

        SPlanPredicate Predicate(const Json& value, SParseBudget& budget)
        {
            Object(value, {"input", "op", "constant"});
            Exact(value.at("input"), "input");
            Charge(budget.IdentifierBytes, 5);
            const auto comparison = Text(value.at("op"));
            Require(comparison == "equal" || comparison == "less_than");
            const auto& constant = value.at("constant");
            Object(constant, {"type", "value"});
            Exact(constant.at("type"), "uint64");
            SPlanPredicate predicate;
            predicate.Comparison =
                comparison == "equal" ? EComparison::Equal : EComparison::LessThan;
            Require(detail::Decimal(Text(constant.at("value")), predicate.Constant));
            return predicate;
        }

        std::string Child(const Json& value, bool body, SParseBudget& budget)
        {
            Object(value, {"definition", "inputs", "outputs"});
            const auto& inputs = value.at("inputs");
            Object(inputs, {"input"});
            Exact(inputs.at("input"), "input");
            const auto& outputs = value.at("outputs");
            const auto* name = body ? "input" : "output";
            Object(outputs, {name});
            Exact(outputs.at(name), "output");
            Charge(budget.IdentifierBytes, 16 + std::string_view{name}.size());
            return Name(value.at("definition"), budget);
        }

        SPlanDefinition Definition(const Json& value, SParseBudget& budget)
        {
            SPlanDefinition definition;
            Charge(budget.Ports, 2);
            const auto kind = Text(value.at("kind"));
            definition.Name = Name(value.at("name"), budget);
            if (kind == "sequence" || kind == "graph")
            {
                Object(value, {"name", "kind", "nodes", "outputs"});
                definition.Kind = kind == "sequence" ? EPlanKind::Sequence : EPlanKind::Graph;
                const auto& nodes = value.at("nodes");
                Require(nodes.is_array());
                Charge(budget.Nodes, nodes.size());
                Require(nodes.size() <= budget.Ports / 2, std::errc::value_too_large);
                Charge(budget.Ports, nodes.size() * 2);
                definition.Nodes.reserve(nodes.size());
                for (const auto& entry : nodes)
                {
                    SPlanNode node;
                    if (definition.Kind == EPlanKind::Sequence)
                    {
                        Object(entry, {"name", "contribution", "contract", "inputs"});
                        node.Offer.emplace();
                        auto& offer = *node.Offer;
                        Selector(entry.at("contribution"), offer.Contribution,
                                 offer.ContributionVersion, budget);
                        Selector(entry.at("contract"), offer.Contract, offer.ContractVersion,
                                 budget);
                    }
                    else
                    {
                        Object(entry, {"name", "definition", "inputs"});
                        node.Definition = Name(entry.at("definition"), budget);
                    }
                    node.Name = Name(entry.at("name"), budget);
                    Require(!std::ranges::any_of(definition.Nodes,
                                                [&](const SPlanNode& previous)
                                                { return previous.Name == node.Name; }));
                    node.Input = Port(entry.at("inputs"), "input", budget);
                    Require(Available(definition.Nodes, node.Input));
                    definition.Nodes.push_back(std::move(node));
                }
                definition.Output = Port(value.at("outputs"), "output", budget);
                // M07 cannot publish a borrowed outer input as an owned result.
                Require(!definition.Output.Node.empty() &&
                        Available(definition.Nodes, definition.Output));
                return definition;
            }

            // Predicate and two child call sites are explicit, bounded
            // structural occurrences even when a branch is not selected.
            Charge(budget.Nodes, 3);
            Charge(budget.Connections, 6);
            Charge(budget.Ports, 6);
            definition.Predicate = Predicate(value.at("predicate"), budget);
            if (kind == "conditional")
            {
                Object(value, {"name", "kind", "predicate", "when_true", "when_false"});
                definition.Kind = EPlanKind::Conditional;
                definition.First = Child(value.at("when_true"), false, budget);
                definition.Second = Child(value.at("when_false"), false, budget);
            }
            else
            {
                Require(kind == "repetition");
                Object(value, {"name", "kind", "predicate", "body", "finalizer", "max_iterations"});
                definition.Kind = EPlanKind::Repetition;
                const auto iterations = Unsigned(value.at("max_iterations"));
                Require(iterations <= MaximumIterations, std::errc::value_too_large);
                definition.MaxIterations = static_cast<std::size_t>(iterations);
                definition.First = Child(value.at("body"), true, budget);
                definition.Second = Child(value.at("finalizer"), false, budget);
            }
            return definition;
        }

        std::size_t Find(const SCompositionPlan& plan, std::string_view name)
        {
            for (std::size_t index = 0; index < plan.Definitions.size(); ++index)
                if (plan.Definitions[index].Name == name)
                    return index;
            throw std::errc::invalid_argument;
        }

        // Local conservative expansion is an early refusal, not a substitute
        // for M07's checks over actual contract and endpoint associations.
        class Structure final
        {
        public:
            explicit Structure(const SCompositionPlan& plan) noexcept : Plan_(plan)
            {
            }
            void Check()
            {
                Visit(Find(Plan_, Plan_.Entry), 1);
                for (std::size_t index = 0; index < Plan_.Definitions.size(); ++index)
                    Require(Reached_[index]);
            }

        private:
            void Visit(std::size_t index, std::size_t depth)
            {
                Require(depth <= MaximumExpansionDepth, std::errc::value_too_large);
                Require(!Active_[index]);
                Charge(Activations_, 1);
                Active_[index] = true;
                Reached_[index] = true;
                const auto& definition = Plan_.Definitions[index];
                switch (definition.Kind)
                {
                case EPlanKind::Sequence:
                    Charge(Activations_, definition.Nodes.size());
                    Charge(Leaves_, definition.Nodes.size());
                    break;
                case EPlanKind::Graph:
                    for (const auto& node : definition.Nodes)
                        Visit(Find(Plan_, node.Definition), depth + 1);
                    break;
                case EPlanKind::Conditional:
                case EPlanKind::Repetition:
                {
                    const auto first = Find(Plan_, definition.First);
                    const auto second = Find(Plan_, definition.Second);
                    Require(Plan_.Definitions[first].Kind == EPlanKind::Sequence &&
                            Plan_.Definitions[second].Kind == EPlanKind::Sequence);
                    const auto iterations = definition.Kind == EPlanKind::Conditional
                                                ? std::size_t{1}
                                                : definition.MaxIterations;
                    const auto predicates =
                        definition.Kind == EPlanKind::Conditional ? 1 : iterations + 1;
                    // M07 charges the predicate sequence and its single node.
                    Charge(Activations_, 2 * predicates);
                    Charge(Leaves_, predicates);
                    // A zero-budget body is still a declared sequence, but its
                    // impossible execution must not consume expansion budget.
                    if (iterations == 0)
                    {
                        Require(depth < MaximumExpansionDepth, std::errc::value_too_large);
                        Reached_[first] = true;
                    }
                    for (std::size_t count = 0; count < iterations; ++count)
                        Visit(first, depth + 1);
                    Visit(second, depth + 1);
                    break;
                }
                }
                Active_[index] = false;
            }

            const SCompositionPlan& Plan_;
            std::array<bool, MaximumDefinitions> Active_{};
            std::array<bool, MaximumDefinitions> Reached_{};
            std::size_t Activations_ = MaximumActivations;
            std::size_t Leaves_ = MaximumLeafInvocations;
        };

        SCompositionPlan Decode(const Json& root)
        {
            Object(root, {"schema", "plan", "entry", "definitions"});
            Require(Unsigned(root.at("schema")) == 1);
            SParseBudget budget;
            SCompositionPlan plan;
            Selector(root.at("plan"), plan.Id, plan.Version, budget);
            plan.Entry = Name(root.at("entry"), budget);
            const auto& definitions = root.at("definitions");
            Require(definitions.is_array() && !definitions.empty());
            Require(definitions.size() <= MaximumDefinitions, std::errc::value_too_large);
            plan.Definitions.reserve(definitions.size());
            for (const auto& value : definitions)
            {
                auto definition = Definition(value, budget);
                Require(!std::ranges::any_of(plan.Definitions,
                                            [&](const SPlanDefinition& previous)
                                            { return previous.Name == definition.Name; }));
                plan.Definitions.push_back(std::move(definition));
            }
            Structure{plan}.Check();
            return plan;
        }
    } // namespace

    TResult<SCompositionPlan> ParseCompositionPlan(std::string_view bytes) noexcept
    {
        if (bytes.size() > MaximumPlanBytes)
            return std::unexpected(std::make_error_code(std::errc::file_too_large));
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        if (bytes.empty() || bytes.find('\0') != std::string_view::npos ||
            bytes.starts_with("\xEF\xBB\xBF"))
            return std::unexpected(invalid);
        try
        {
            PlanSax sax;
            if (!Json::sax_parse(bytes.begin(), bytes.end(), &sax, Json::input_format_t::json,
                                 true, false) ||
                !sax.Complete())
                return std::unexpected(sax.Limit()
                                           ? std::make_error_code(std::errc::value_too_large)
                                           : invalid);
            return Decode(Json::parse(bytes.begin(), bytes.end()));
        }
        catch (std::errc error)
        {
            return std::unexpected(std::make_error_code(error));
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            return std::unexpected(invalid);
        }
    }
} // namespace ue::host
