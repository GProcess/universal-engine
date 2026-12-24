#pragma once

#include <ue/composition/CompositionDefinition.hpp>
#include <ue/execution/Temporal.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace ue::composition
{
    struct SNativeSequenceEndpoint
    {
        std::reference_wrapper<const invocation::InvocationEndpoint> Endpoint;
        invocation::SInvocationPolicy Policy;
    };

    struct SProtectedSequenceEndpoint
    {
        std::reference_wrapper<const invocation::ProtectedInvocationEndpoint> Endpoint;
        authority::AuthorityScopeView Authority;
        invocation::SProtectedInvocationPolicy Policy;
    };

    struct SSequenceStep
    {
        std::size_t Node;
        std::reference_wrapper<const contributions::ContributionBinding> Binding;
        std::variant<SNativeSequenceEndpoint, SProtectedSequenceEndpoint> Endpoint;
    };

    // A scope for every node index, including empty scopes for native nodes.
    // These views are borrowed only during a scoped call.
    using SequenceAuthorityScopes = std::span<const authority::AuthorityScopeView>;

    using SequenceAdmissionOperation = TResult<void> (*)(const CompositionDefinition&,
                                                         contract::ArgumentSequenceView);

    struct SSequencePolicy
    {
        SequenceAdmissionOperation Admit = nullptr;
        contract::PropertyAssessmentOperation AssessProperty = nullptr;
        contract::SArgumentValidationPolicy Arguments = {};
    };

    struct SSequenceControl
    {
        std::stop_token Stop = {};
        execution::OptionalDeadline Deadline = std::nullopt;
    };

    enum class ESequencePhase
    {
        Preflight,
        Admission,
        MandatoryProperties,
        BeforeExecution,
        Boundary,
        NodeInvocation,
        AfterExecution
    };

    // CompletedNodes counts only successful invocations, not attempted effects.
    // NoNode identifies a failure outside a selected node.
    struct SSequenceFailure
    {
        ESequencePhase Phase;
        std::error_code Error;
        std::size_t CompletedNodes;
        std::size_t Node;
        std::optional<invocation::SInvocationFailure> Invocation;
    };

    class SequencePlan;

    // Owns successful node payload bundles; names/associations remain borrowed.
    // No value borrowed directly from a composite input may appear in Arguments().
    class SequenceOutputs final
    {
    public:
        SequenceOutputs(const SequenceOutputs&) = delete;
        SequenceOutputs& operator=(const SequenceOutputs&) = delete;
        SequenceOutputs& operator=(SequenceOutputs&&) = delete;

        SequenceOutputs(SequenceOutputs&& other) noexcept
            : Owners_(std::move(other.Owners_)), Arguments_(std::move(other.Arguments_)),
              Order_(std::move(other.Order_))
        {
            other.Arguments_.clear();
            other.Order_.clear();
            other.Owners_.clear();
        }

        ~SequenceOutputs()
        {
            while (!Order_.empty())
            {
                Owners_[Order_.back()].reset();
                Order_.pop_back();
            }
        }

        [[nodiscard]] contract::ArgumentSequenceView Arguments() const& noexcept
        {
            return Arguments_;
        }

        contract::ArgumentSequenceView Arguments() const&& = delete;

        [[nodiscard]] const contract::SNamedArgument* Find(std::string_view name) const& noexcept
        {
            for (const auto& argument : Arguments_)
            {
                if (argument.Name == name)
                {
                    return &argument;
                }
            }

            return nullptr;
        }

        const contract::SNamedArgument* Find(std::string_view) const&& = delete;

    private:
        friend class SequencePlan;

        explicit SequenceOutputs(std::size_t nodes, std::size_t outputs) : Owners_(nodes)
        {
            Arguments_.reserve(outputs);
            Order_.reserve(nodes);
        }

        std::vector<std::optional<invocation::InvocationOutputs>> Owners_;
        std::vector<contract::SNamedArgument> Arguments_;
        std::vector<std::size_t> Order_;
    };

    using SequenceResult = std::expected<SequenceOutputs, SSequenceFailure>;

    // Ordered, synchronous trusted-native execution. The definition, contracts,
    // bindings, endpoints, scopes and their owners must remain stable and live.
    // No callbacks run during creation or structural preflight.
    class SequencePlan final
    {
    public:
        SequencePlan(const SequencePlan&) = delete;
        SequencePlan& operator=(const SequencePlan&) = delete;
        SequencePlan& operator=(SequencePlan&&) = delete;

        SequencePlan(SequencePlan&& other) noexcept
            : Definition_(std::exchange(other.Definition_, nullptr)),
              Steps_(std::move(other.Steps_))
        {
        }

        [[nodiscard]] static TResult<SequencePlan>
        Create(std::reference_wrapper<const CompositionDefinition> definition,
               std::span<const SSequenceStep> steps)
        {
            const auto& graph = definition.get();

            if (const auto checked = CheckShape(graph, steps); !checked)
            {
                return std::unexpected(checked.error());
            }

            std::vector<std::size_t> positions(steps.size(), NoNode);

            for (std::size_t i = 0; i < steps.size(); ++i)
            {
                const auto node = steps[i].Node;

                if (node >= positions.size() || positions[node] != NoNode)
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                positions[node] = i;

                if (const auto checked = CheckStep(graph, steps[i]); !checked)
                {
                    return std::unexpected(checked.error());
                }
            }

            for (const auto& link : graph.Connections())
            {
                if (link.Source.Role == EPortRole::NodeOutput &&
                    link.Target.Role == EPortRole::NodeInput &&
                    positions[link.Source.Node] >= positions[link.Target.Node])
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }
            }

            return SequencePlan{graph, std::vector<SSequenceStep>{steps.begin(), steps.end()}};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Definition_ != nullptr && Definition_->HasValue();
        }

        [[nodiscard]] std::optional<contract::ContractView> Interface() const noexcept
        {
            return HasValue() ? Definition_->Interface() : std::nullopt;
        }

        [[nodiscard]] std::span<const SSequenceStep> Steps() const& noexcept
        {
            return HasValue() ? std::span<const SSequenceStep>{Steps_}
                              : std::span<const SSequenceStep>{};
        }

        std::span<const SSequenceStep> Steps() const&& = delete;

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (const auto checked = CheckShape(*Definition_, Steps_); !checked)
            {
                return checked;
            }

            for (const auto& step : Steps_)
            {
                if (const auto checked = CheckStep(*Definition_, step); !checked)
                {
                    return checked;
                }
            }

            return {};
        }

        [[nodiscard]] TResult<void> CheckScopes(SequenceAuthorityScopes scopes) const noexcept
        {
            if (!HasValue() || scopes.size() != Steps_.size())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            for (const auto& step : Steps_)
            {
                if (step.Node >= scopes.size() ||
                    (std::holds_alternative<SNativeSequenceEndpoint>(step.Endpoint) &&
                     !scopes[step.Node].empty()))
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }
            }

            return {};
        }

        // Returned failures preserve completed progress and the original node
        // failure. Exceptions propagate per existing invocation boundaries;
        // destruction releases owned storage, not external effects.
        [[nodiscard]] SequenceResult Execute(contract::ArgumentSequenceView inputs,
                                             SSequencePolicy policy,
                                             SSequenceControl control = {}) const
        {
            return ExecuteImpl(inputs, policy, control, std::nullopt);
        }

        // Never consult stored grants when explicit call scopes are supplied.
        [[nodiscard]] SequenceResult ExecuteScoped(contract::ArgumentSequenceView inputs,
                                                   SSequencePolicy policy,
                                                   SequenceAuthorityScopes scopes,
                                                   SSequenceControl control = {}) const
        {
            return ExecuteImpl(inputs, policy, control, scopes);
        }

    private:
        [[nodiscard]] SequenceResult
        ExecuteImpl(contract::ArgumentSequenceView inputs, SSequencePolicy policy,
                    SSequenceControl control,
                    std::optional<SequenceAuthorityScopes> scopes) const
        {
            using Phase = ESequencePhase;

            if (const auto checked = CheckAssociations(); !checked)
            {
                return Fail(Phase::Preflight, checked.error(), 0);
            }

            if (scopes)
            {
                if (const auto checked = CheckScopes(*scopes); !checked)
                {
                    return Fail(Phase::Preflight, checked.error(), 0);
                }
            }

            const auto interface = *Definition_->Interface();
            const auto& signature = interface.Signature();

            if (inputs.size() > signature.Inputs().size())
            {
                return Fail(Phase::Preflight, std::make_error_code(std::errc::invalid_argument), 0);
            }

            if (const auto checked = contract::CheckInputs(signature, inputs, policy.Arguments);
                !checked)
            {
                return Fail(Phase::Preflight, checked.error(), 0);
            }

            if (policy.Admit == nullptr)
            {
                return Fail(Phase::Admission, std::make_error_code(std::errc::permission_denied),
                            0);
            }

            if (const auto stopped = CheckBoundary(control); !stopped)
            {
                return Fail(Phase::Boundary, stopped.error(), 0);
            }

            // All orchestration storage is allocated before the first callback.
            // Node invocations may still allocate their own output storage.
            SequenceOutputs result{Steps_.size(), signature.Outputs().size()};
            std::size_t maxInputs = 0;

            for (const auto& node : Definition_->Nodes())
            {
                if (node.Contract.Signature().Inputs().size() > maxInputs)
                {
                    maxInputs = node.Contract.Signature().Inputs().size();
                }
            }

            std::vector<contract::SNamedArgument> arguments;
            arguments.reserve(maxInputs);

            if (const auto admitted = policy.Admit(*Definition_, inputs); !admitted)
            {
                return Fail(Phase::Admission, admitted.error(), 0);
            }

            if (const auto checked = interface.CheckMandatoryProperties(policy.AssessProperty);
                !checked)
            {
                return Fail(Phase::MandatoryProperties, checked.error(), 0);
            }

            if (const auto checked = interface.ValidateBefore(inputs, policy.Arguments); !checked)
            {
                return Fail(Phase::BeforeExecution, checked.error(), 0);
            }

            std::size_t completed = 0;

            for (const auto& step : Steps_)
            {
                if (const auto stopped = CheckBoundary(control); !stopped)
                {
                    return Fail(Phase::Boundary, stopped.error(), completed, step.Node);
                }

                arguments.clear();
                const auto requirements =
                    Definition_->Nodes()[step.Node].Contract.Signature().Inputs();

                for (const auto& link : Definition_->Connections())
                {
                    if (link.Target.Role != EPortRole::NodeInput || link.Target.Node != step.Node)
                    {
                        continue;
                    }

                    if (const auto* value = FindSource(*Definition_, result, inputs, link.Source))
                    {
                        arguments.push_back({requirements[link.Target.Port].Name(), value->Value});
                    }
                }

                auto invoked =
                    std::visit([&](const auto& endpoint) -> invocation::InvocationResult
                               { return InvokeStep(step, endpoint, arguments, scopes); },
                               step.Endpoint);

                if (!invoked)
                {
                    return Fail(Phase::NodeInvocation, invoked.error().Error, completed, step.Node,
                                invoked.error());
                }

                result.Owners_[step.Node].emplace(std::move(*invoked));
                result.Order_.push_back(step.Node);
                ++completed;
            }

            if (const auto stopped = CheckBoundary(control); !stopped)
            {
                return Fail(Phase::Boundary, stopped.error(), completed);
            }

            for (const auto& link : Definition_->Connections())
            {
                if (link.Target.Role != EPortRole::CompositionOutput)
                {
                    continue;
                }

                if (const auto* value = FindSource(*Definition_, result, inputs, link.Source))
                {
                    result.Arguments_.push_back(
                        {signature.Outputs()[link.Target.Port].Name(), value->Value});
                }
            }

            if (const auto checked =
                    interface.ValidateAfter(inputs, result.Arguments(), policy.Arguments);
                !checked)
            {
                return Fail(Phase::AfterExecution, checked.error(), completed);
            }

            if (const auto stopped = CheckBoundary(control); !stopped)
            {
                return Fail(Phase::Boundary, stopped.error(), completed);
            }

            return result;
        }

        [[nodiscard]] static TResult<void> CheckShape(const CompositionDefinition& definition,
                                                      std::span<const SSequenceStep> steps) noexcept
        {
            if (!definition.HasValue() || !definition.Interface())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (steps.size() != definition.Nodes().size())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            if (const auto checked = definition.Interface()->CheckAssociations(); !checked)
            {
                return checked;
            }

            for (const auto& link : definition.Connections())
            {
                if (link.Source.Role == EPortRole::CompositionInput &&
                    link.Target.Role == EPortRole::CompositionOutput)
                {
                    // A borrowed external value cannot become an owned result.
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }
            }

            return {};
        }

        [[nodiscard]] static TResult<void> CheckStep(const CompositionDefinition& definition,
                                                     const SSequenceStep& step) noexcept
        {
            if (const auto checked = definition.CheckBinding(step.Node, step.Binding); !checked)
            {
                return checked;
            }

            return std::visit([&](const auto& endpoint) -> TResult<void>
                              { return CheckEndpoint(step.Binding.get(), endpoint); },
                              step.Endpoint);
        }

        [[nodiscard]] static TResult<void>
        CheckEndpoint(const contributions::ContributionBinding& binding,
                      const SNativeSequenceEndpoint& endpoint) noexcept
        {
            if (const auto checked = endpoint.Endpoint.get().CheckBinding(binding); !checked)
            {
                return checked;
            }

            for (const auto& property : binding.RequestedContract().Declarations()->Properties())
            {
                if (property.Kind() != contract::EContractPropertyKind::Guarantee)
                {
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }
            }

            if (endpoint.Policy.Admit == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }

        [[nodiscard]] static TResult<void>
        CheckEndpoint(const contributions::ContributionBinding& binding,
                      const SProtectedSequenceEndpoint& endpoint) noexcept
        {
            if (const auto checked = endpoint.Endpoint.get().Effects().CheckBinding(binding);
                !checked)
            {
                return checked;
            }

            if (endpoint.Policy.Admit == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }

        [[nodiscard]] static invocation::InvocationResult
        InvokeStep(const SSequenceStep& step, const SNativeSequenceEndpoint& endpoint,
                   contract::ArgumentSequenceView inputs,
                   std::optional<SequenceAuthorityScopes>)
        {
            return invocation::Invoke(step.Binding, endpoint.Endpoint, inputs, endpoint.Policy);
        }

        [[nodiscard]] static invocation::InvocationResult
        InvokeStep(const SSequenceStep& step, const SProtectedSequenceEndpoint& endpoint,
                   contract::ArgumentSequenceView inputs,
                   std::optional<SequenceAuthorityScopes> scopes)
        {
            const auto authority = scopes ? (*scopes)[step.Node] : endpoint.Authority;
            return invocation::InvokeProtected(step.Binding, endpoint.Endpoint, inputs, authority,
                                               endpoint.Policy);
        }

        [[nodiscard]] static const contract::SNamedArgument*
        FindSource(const CompositionDefinition& definition, const SequenceOutputs& result,
                   contract::ArgumentSequenceView inputs, SResolvedPort source) noexcept
        {
            if (source.Role == EPortRole::CompositionInput)
            {
                const auto name = definition.Interface()->Signature().Inputs()[source.Port].Name();

                for (const auto& argument : inputs)
                {
                    if (argument.Name == name)
                    {
                        return &argument;
                    }
                }

                return nullptr;
            }

            const auto name =
                definition.Nodes()[source.Node].Contract.Signature().Outputs()[source.Port].Name();
            const auto& owner = result.Owners_[source.Node];

            return owner ? owner->Find(name) : nullptr;
        }

        [[nodiscard]] static TResult<void> CheckBoundary(const SSequenceControl& control) noexcept
        {
            if (control.Stop.stop_requested())
            {
                return std::unexpected(std::make_error_code(std::errc::operation_canceled));
            }

            if (control.Deadline &&
                execution::IsExpired(control.Deadline, execution::MonotonicClock::now()))
            {
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }

            return {};
        }

        [[nodiscard]] static std::unexpected<SSequenceFailure>
        Fail(ESequencePhase phase, std::error_code error, std::size_t completed,
             std::size_t node = NoNode,
             std::optional<invocation::SInvocationFailure> invocation = std::nullopt) noexcept
        {
            return std::unexpected(
                SSequenceFailure{phase, error ? error : make_error_code(EErrorCode::InvalidState),
                                 completed, node, invocation});
        }

        SequencePlan(const CompositionDefinition& definition,
                     std::vector<SSequenceStep> steps) noexcept
            : Definition_(&definition), Steps_(std::move(steps))
        {
        }

        const CompositionDefinition* Definition_;
        std::vector<SSequenceStep> Steps_;
    };
} // namespace ue::composition
