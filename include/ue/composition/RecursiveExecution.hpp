#pragma once

#include <ue/composition/ControlPlan.hpp>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace ue::host
{
    class ExecutableComposition;
}

namespace ue::composition
{
    struct SComposedEndpoint;

    using ComposedAdmissionOperation = TResult<void> (*)(const contributions::ContributionBinding&,
                                                         const SComposedEndpoint&,
                                                         contract::ArgumentSequenceView,
                                                         contract::SArgumentValidationPolicy);

    struct SComposedPolicy
    {
        ComposedAdmissionOperation Admit = nullptr;
        contract::PropertyAssessmentOperation AssessProperty = nullptr;
        contract::SArgumentValidationPolicy Arguments = {};
    };

    struct SComposedStep
    {
        std::size_t Node;
        std::reference_wrapper<const contributions::ContributionBinding> Binding;
        std::reference_wrapper<const SComposedEndpoint> Endpoint;
        SComposedPolicy Policy;
    };

    struct SComposedGraph
    {
        std::reference_wrapper<const CompositionDefinition> Definition;
        std::span<const SComposedStep> Steps;
    };

    struct SComposedSequence
    {
        std::reference_wrapper<const SequencePlan> Plan;
        SSequencePolicy Policy;
    };

    struct SComposedControl
    {
        std::reference_wrapper<const ControlPlan> Plan;
        SControlPolicy Policy;
    };

    // Stable borrowed definitions only. The caller must keep these associations,
    // including the step arrays, immutable throughout validation and execution.
    // Registration of Contribution does not establish admission or trust.
    struct SComposedEndpoint
    {
        contributions::ContributionView Contribution;
        std::variant<SComposedSequence, SComposedControl, SComposedGraph> Body;
    };

    using ComposedScope = std::variant<SequenceAuthorityScopes, SControlScopes>;

    struct SRecursiveLimits
    {
        std::size_t MaxDepth;
        std::size_t MaxActivations;
        std::size_t MaxInvocations;
    };

    enum class ERecursivePhase
    {
        Preflight,
        Boundary,
        Admission,
        MandatoryProperties,
        BeforeExecution,
        Child,
        AfterExecution
    };

    struct SRecursiveFailure
    {
        ERecursivePhase Phase;
        std::error_code Error;
        std::vector<std::size_t> Path;
        std::size_t CompletedInvocations;
        std::variant<std::monostate, SSequenceFailure, SControlFailure> Child;
    };

    class RecursiveExecution;

    class RecursiveOutputs final
    {
    public:
        RecursiveOutputs(const RecursiveOutputs&) = delete;
        RecursiveOutputs& operator=(const RecursiveOutputs&) = delete;
        RecursiveOutputs& operator=(RecursiveOutputs&&) = delete;

        RecursiveOutputs(RecursiveOutputs&& other) noexcept
            : Owners_(std::move(other.Owners_)), Arguments_(std::move(other.Arguments_)),
              Completed_(std::exchange(other.Completed_, 0))
        {
            other.Arguments_.clear();
            other.Owners_.clear();
        }

        ~RecursiveOutputs()
        {
            while (!Owners_.empty())
            {
                Owners_.pop_back();
            }
        }

        [[nodiscard]] contract::ArgumentSequenceView Arguments() const& noexcept
        {
            return Arguments_;
        }

        contract::ArgumentSequenceView Arguments() const&& = delete;

        [[nodiscard]] std::size_t CompletedInvocations() const noexcept
        {
            return Completed_;
        }

    private:
        friend class RecursiveExecution;
        using Owner = std::variant<SequenceOutputs, ControlOutputs>;
        RecursiveOutputs() = default;
        std::vector<Owner> Owners_;
        std::vector<contract::SNamedArgument> Arguments_;
        std::size_t Completed_ = 0;
    };

    using RecursiveResult = std::expected<RecursiveOutputs, SRecursiveFailure>;

    // One finite, explicitly associated call tree. Scope entries are supplied
    // in depth-first execution order, one per sequence/control block occurrence.
    // Repeated occurrences of the same endpoint have independent entries.
    class RecursiveExecution final
    {
    public:
        // A conservative native stack ceiling in addition to the caller limit.
        static constexpr std::size_t MaxNativeDepth = 64;

        // Structural validation performs no admission or behavior callbacks.
        [[nodiscard]] static std::expected<void, SRecursiveFailure>
        Validate(const contributions::ContributionBinding& binding,
                 const SComposedEndpoint& endpoint, SComposedPolicy policy,
                 std::span<const ComposedScope> scopes, SRecursiveLimits limits)
        {
            RecursiveExecution call{scopes, limits, {}};
            return call.Prepare(binding, endpoint, policy);
        }

        [[nodiscard]] static RecursiveResult
        Execute(const contributions::ContributionBinding& binding,
                const SComposedEndpoint& endpoint, contract::ArgumentSequenceView inputs,
                SComposedPolicy policy, std::span<const ComposedScope> scopes,
                SRecursiveLimits limits, SSequenceControl control = {})
        {
            return ExecuteObserved(binding, endpoint, inputs, policy, scopes, limits, control,
                                   nullptr, nullptr);
        }

    private:
        friend class ue::host::ExecutableComposition;

        // Private optional-host observation, without changing the existing
        // public execution result or its semantics.
        static RecursiveResult ExecuteObserved(const contributions::ContributionBinding& binding,
                                               const SComposedEndpoint& endpoint,
                                               contract::ArgumentSequenceView inputs,
                                               SComposedPolicy policy,
                                               std::span<const ComposedScope> scopes,
                                               SRecursiveLimits limits, SSequenceControl control,
                                               std::size_t* leaves, std::size_t* iterations)
        {
            RecursiveExecution call{scopes, limits, control};
            call.Leaves_ = leaves;
            call.Iterations_ = iterations;
            if (leaves)
                *leaves = 0;
            if (iterations)
                *iterations = 0;
            if (const auto checked = call.Prepare(binding, endpoint, policy); !checked)
            {
                return std::unexpected(checked.error());
            }
            call.Result_.Owners_.reserve(scopes.size());
            call.ScopeIndex_ = 0;
            auto arguments = call.Run(binding, endpoint, inputs, policy);
            if (!arguments)
            {
                return std::unexpected(arguments.error());
            }
            call.Result_.Arguments_ = std::move(*arguments);
            return std::move(call.Result_);
        }

        using Arguments = std::vector<contract::SNamedArgument>;
        using Failure = std::unexpected<SRecursiveFailure>;
        using Checked = std::expected<void, SRecursiveFailure>;
        using ChildFailure = std::variant<std::monostate, SSequenceFailure, SControlFailure>;

        RecursiveExecution(std::span<const ComposedScope> scopes, SRecursiveLimits limits,
                           SSequenceControl control)
            : Scopes_(scopes), Limits_(limits), Control_(control)
        {
        }

        [[nodiscard]] static std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }

        [[nodiscard]] static std::error_code TooLarge() noexcept
        {
            return std::make_error_code(std::errc::value_too_large);
        }

        [[nodiscard]] static bool Same(contract::ContractView a, contract::ContractView b) noexcept
        {
            return &a.Signature() == &b.Signature() && a.Conditions() == b.Conditions() &&
                   a.Declarations() == b.Declarations();
        }

        [[nodiscard]] Failure Fail(ERecursivePhase phase, std::error_code error,
                                   ChildFailure child = {}) const
        {
            return std::unexpected(
                SRecursiveFailure{phase, error ? error : make_error_code(EErrorCode::InvalidState),
                                  Path_, Result_.Completed_, std::move(child)});
        }

        [[nodiscard]] TResult<void> Boundary() const noexcept
        {
            if (Control_.Stop.stop_requested())
            {
                return std::unexpected(std::make_error_code(std::errc::operation_canceled));
            }
            if (execution::IsExpired(Control_.Deadline, execution::MonotonicClock::now()))
            {
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }
            return {};
        }

        [[nodiscard]] static bool Charge(std::size_t& remaining, std::size_t count) noexcept
        {
            if (count > remaining)
            {
                return false;
            }
            remaining -= count;
            return true;
        }

        [[nodiscard]] Checked Prepare(const contributions::ContributionBinding& binding,
                                      const SComposedEndpoint& endpoint, SComposedPolicy policy)
        {
            if (Limits_.MaxDepth == 0 || Limits_.MaxDepth > MaxNativeDepth)
            {
                return Fail(ERecursivePhase::Preflight, TooLarge());
            }
            Path_.reserve(Limits_.MaxDepth);
            Active_.reserve(Limits_.MaxDepth);
            if (const auto checked = Preflight(binding, endpoint, policy); !checked)
            {
                return checked;
            }
            if (ScopeIndex_ != Scopes_.size())
            {
                return Fail(ERecursivePhase::Preflight, Invalid());
            }
            return {};
        }

        [[nodiscard]] Checked Preflight(const contributions::ContributionBinding& binding,
                                        const SComposedEndpoint& endpoint, SComposedPolicy policy)
        {
            constexpr auto phase = ERecursivePhase::Preflight;
            if (Active_.size() == Limits_.MaxDepth || !Charge(Limits_.MaxActivations, 1))
            {
                return Fail(phase, TooLarge());
            }
            if (const auto checked = binding.CheckAssociations(); !checked)
            {
                return Fail(phase, checked.error());
            }
            if (const auto checked = endpoint.Contribution.CheckAssociations(); !checked)
            {
                return Fail(phase, checked.error());
            }
            const auto offered = endpoint.Contribution.Contract();
            const auto selected = binding.Contribution();
            const auto view = binding.RequestedContract();
            if (!offered || !selected.Contract() ||
                &selected.Descriptor() != &endpoint.Contribution.Descriptor() ||
                !Same(*selected.Contract(), *offered) || !Same(view, *offered))
            {
                return Fail(phase, Invalid());
            }
            if (policy.Admit == nullptr)
            {
                return Fail(phase, std::make_error_code(std::errc::permission_denied));
            }
            for (const auto* active : Active_)
            {
                const auto& a = active->Contribution.Descriptor();
                const auto& b = endpoint.Contribution.Descriptor();
                if (active == &endpoint ||
                    (a.Id() == b.Id() && information::VersionsEqual(a.Version(), b.Version())))
                {
                    return Fail(phase, Invalid());
                }
            }
            Active_.push_back(&endpoint);

            const auto checked =
                std::visit([&](const auto& body) { return CheckBody(view, body); }, endpoint.Body);
            Active_.pop_back();
            return checked;
        }

        [[nodiscard]] Checked CheckBody(contract::ContractView view, const SComposedSequence& body)
        {
            constexpr auto phase = ERecursivePhase::Preflight;
            const auto& plan = body.Plan.get();
            if (!plan.Interface() || !Same(view, *plan.Interface()) ||
                body.Policy.Admit == nullptr || ScopeIndex_ >= Scopes_.size() ||
                !std::holds_alternative<SequenceAuthorityScopes>(Scopes_[ScopeIndex_]))
            {
                return Fail(phase, Invalid());
            }
            if (const auto checked = plan.CheckAssociations(); !checked)
            {
                return Fail(phase, checked.error());
            }
            if (const auto checked =
                    plan.CheckScopes(std::get<SequenceAuthorityScopes>(Scopes_[ScopeIndex_++]));
                !checked)
            {
                return Fail(phase, checked.error());
            }
            if (!Charge(Limits_.MaxActivations, plan.Steps().size()) ||
                !Charge(Limits_.MaxInvocations, plan.Steps().size()))
            {
                return Fail(phase, TooLarge());
            }
            return {};
        }

        [[nodiscard]] Checked CheckBody(contract::ContractView view, const SComposedControl& body)
        {
            constexpr auto phase = ERecursivePhase::Preflight;
            const auto& plan = body.Plan.get();
            if (!Same(view, plan.Interface()) || body.Policy.Admit == nullptr ||
                ScopeIndex_ >= Scopes_.size() ||
                !std::holds_alternative<SControlScopes>(Scopes_[ScopeIndex_]))
            {
                return Fail(phase, Invalid());
            }
            if (const auto checked =
                    plan.CheckScopes(std::get<SControlScopes>(Scopes_[ScopeIndex_++]));
                !checked)
            {
                return Fail(phase, checked.error());
            }
            if (const auto checked =
                    plan.ChargeExpansion(Limits_.MaxActivations, Limits_.MaxInvocations);
                !checked)
            {
                return Fail(phase, checked.error());
            }
            return {};
        }

        [[nodiscard]] Checked CheckBody(contract::ContractView view, const SComposedGraph& body)
        {
            constexpr auto phase = ERecursivePhase::Preflight;
            const auto& graph = body.Definition.get();
            if (!graph.Interface() || !Same(view, *graph.Interface()) ||
                body.Steps.size() != graph.Nodes().size())
            {
                return Fail(phase, Invalid());
            }
            if (body.Steps.size() > Limits_.MaxActivations)
            {
                return Fail(phase, TooLarge());
            }

            std::vector<std::size_t> positions(body.Steps.size(), NoNode);
            for (std::size_t i = 0; i < body.Steps.size(); ++i)
            {
                const auto& step = body.Steps[i];
                if (step.Node >= positions.size() || positions[step.Node] != NoNode)
                {
                    return Fail(phase, Invalid());
                }
                positions[step.Node] = i;
                if (const auto checked = graph.CheckBinding(step.Node, step.Binding); !checked)
                {
                    return Fail(phase, checked.error());
                }
            }
            for (const auto& link : graph.Connections())
            {
                if ((link.Source.Role == EPortRole::CompositionInput &&
                     link.Target.Role == EPortRole::CompositionOutput) ||
                    (link.Source.Role == EPortRole::NodeOutput &&
                     link.Target.Role == EPortRole::NodeInput &&
                     positions[link.Source.Node] >= positions[link.Target.Node]))
                {
                    return Fail(phase, Invalid());
                }
            }
            for (const auto& step : body.Steps)
            {
                Path_.push_back(step.Node);
                auto checked = Preflight(step.Binding, step.Endpoint, step.Policy);
                Path_.pop_back();
                if (!checked)
                {
                    return checked;
                }
            }
            return {};
        }

        [[nodiscard]] std::expected<Arguments, SRecursiveFailure>
        Run(const contributions::ContributionBinding& binding, const SComposedEndpoint& endpoint,
            contract::ArgumentSequenceView inputs, SComposedPolicy policy)
        {
            const auto view = binding.RequestedContract();
            if (const auto checked = Boundary(); !checked)
            {
                return Fail(ERecursivePhase::Boundary, checked.error());
            }
            if (inputs.size() > view.Signature().Inputs().size())
            {
                return Fail(ERecursivePhase::BeforeExecution, Invalid());
            }
            if (const auto checked =
                    contract::CheckInputs(view.Signature(), inputs, policy.Arguments);
                !checked)
            {
                return Fail(ERecursivePhase::BeforeExecution, checked.error());
            }
            if (const auto checked = policy.Admit(binding, endpoint, inputs, policy.Arguments);
                !checked)
            {
                return Fail(ERecursivePhase::Admission, checked.error());
            }
            if (const auto checked = view.CheckMandatoryProperties(policy.AssessProperty); !checked)
            {
                return Fail(ERecursivePhase::MandatoryProperties, checked.error());
            }
            if (const auto checked = view.ValidateBefore(inputs, policy.Arguments); !checked)
            {
                return Fail(ERecursivePhase::BeforeExecution, checked.error());
            }
            if (const auto checked = Boundary(); !checked)
            {
                return Fail(ERecursivePhase::Boundary, checked.error());
            }
            auto outputs =
                std::visit([&](const auto& body) { return RunBody(body, inputs); }, endpoint.Body);
            if (!outputs)
            {
                return outputs;
            }
            if (const auto checked = view.ValidateAfter(inputs, *outputs, policy.Arguments);
                !checked)
            {
                return Fail(ERecursivePhase::AfterExecution, checked.error());
            }
            if (const auto checked = Boundary(); !checked)
            {
                return Fail(ERecursivePhase::Boundary, checked.error());
            }
            return outputs;
        }

        [[nodiscard]] std::expected<Arguments, SRecursiveFailure>
        RunBody(const SComposedSequence& body, contract::ArgumentSequenceView inputs)
        {
            auto result = body.Plan.get().ExecuteScoped(
                inputs, body.Policy, std::get<SequenceAuthorityScopes>(Scopes_[ScopeIndex_++]),
                Control_);
            if (!result)
            {
                Result_.Completed_ += result.error().CompletedNodes;
                if (Leaves_)
                    *Leaves_ += result.error().CompletedNodes;
                return Fail(ERecursivePhase::Child, result.error().Error, result.error());
            }
            Result_.Completed_ += body.Plan.get().Steps().size();
            if (Leaves_)
                *Leaves_ += body.Plan.get().Steps().size();
            const auto args = result->Arguments();
            Arguments outputs{args.begin(), args.end()};
            Result_.Owners_.emplace_back(std::move(*result));
            return outputs;
        }

        [[nodiscard]] std::expected<Arguments, SRecursiveFailure>
        RunBody(const SComposedControl& body, contract::ArgumentSequenceView inputs)
        {
            std::size_t predicates = 0;
            auto result = body.Plan.get().ExecuteImpl(
                inputs, body.Policy, Control_, std::get<SControlScopes>(Scopes_[ScopeIndex_++]),
                Leaves_ ? &predicates : nullptr);
            const auto completed =
                result ? result->CompletedInvocations() : result.error().CompletedInvocations;
            if (Leaves_)
                *Leaves_ += completed - predicates;
            if (Iterations_)
                *Iterations_ +=
                    result ? result->CompletedIterations() : result.error().CompletedIterations;
            Result_.Completed_ += completed;
            if (!result)
            {
                return Fail(ERecursivePhase::Child, result.error().Error, result.error());
            }
            const auto args = result->Arguments();
            Arguments outputs{args.begin(), args.end()};
            Result_.Owners_.emplace_back(std::move(*result));
            return outputs;
        }

        [[nodiscard]] std::expected<Arguments, SRecursiveFailure>
        RunBody(const SComposedGraph& body, contract::ArgumentSequenceView inputs)
        {
            const auto& graph = body.Definition.get();
            std::vector<Arguments> values(graph.Nodes().size());
            const auto find = [&](SResolvedPort source) -> const contract::SNamedArgument*
            {
                const auto outer = source.Role == EPortRole::CompositionInput;
                const auto args =
                    outer ? inputs : contract::ArgumentSequenceView{values[source.Node]};
                const auto name = outer
                                      ? graph.Interface()->Signature().Inputs()[source.Port].Name()
                                      : graph.Nodes()[source.Node]
                                            .Contract.Signature()
                                            .Outputs()[source.Port]
                                            .Name();
                for (const auto& argument : args)
                {
                    if (argument.Name == name)
                    {
                        return &argument;
                    }
                }
                return nullptr;
            };
            for (const auto& step : body.Steps)
            {
                Arguments args;
                const auto ports = graph.Nodes()[step.Node].Contract.Signature().Inputs();
                args.reserve(ports.size());
                for (const auto& link : graph.Connections())
                {
                    if (link.Target.Role == EPortRole::NodeInput && link.Target.Node == step.Node)
                    {
                        if (const auto* value = find(link.Source))
                        {
                            args.push_back({ports[link.Target.Port].Name(), value->Value});
                        }
                    }
                }
                Path_.push_back(step.Node);
                auto result = Run(step.Binding, step.Endpoint, args, step.Policy);
                Path_.pop_back();
                if (!result)
                {
                    return result;
                }
                values[step.Node] = std::move(*result);
            }
            Arguments outputs;
            const auto ports = graph.Interface()->Signature().Outputs();
            outputs.reserve(ports.size());
            for (const auto& link : graph.Connections())
            {
                if (link.Target.Role == EPortRole::CompositionOutput)
                {
                    if (const auto* value = find(link.Source))
                    {
                        outputs.push_back({ports[link.Target.Port].Name(), value->Value});
                    }
                }
            }
            return outputs;
        }

        std::span<const ComposedScope> Scopes_;
        SRecursiveLimits Limits_;
        SSequenceControl Control_;
        std::size_t ScopeIndex_ = 0;
        std::vector<std::size_t> Path_;
        std::vector<const SComposedEndpoint*> Active_;
        RecursiveOutputs Result_;
        std::size_t* Leaves_ = nullptr;
        std::size_t* Iterations_ = nullptr;
    };
} // namespace ue::composition
