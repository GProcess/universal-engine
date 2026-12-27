#pragma once

#include <ue/composition/SequencePlan.hpp>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <system_error>
#include <typeinfo>
#include <utility>
#include <vector>

namespace ue::composition
{
    struct SControlChild
    {
        std::reference_wrapper<const SequencePlan> Plan;
        SSequencePolicy Policy;
    };

    using ControlAdmissionOperation = TResult<void> (*)(contract::ContractView,
                                                        contract::ArgumentSequenceView);

    struct SControlPolicy
    {
        ControlAdmissionOperation Admit = nullptr;
        contract::PropertyAssessmentOperation AssessProperty = nullptr;
        contract::SArgumentValidationPolicy Arguments = {};
    };

    // Explicit, distinct call-site scopes for all three children, even when a
    // branch is not selected. Repeated body calls reuse only the supplied view.
    struct SControlScopes
    {
        SequenceAuthorityScopes Predicate;
        SequenceAuthorityScopes First;
        SequenceAuthorityScopes Second;
    };

    struct SControlLimits
    {
        std::size_t MaxIterations;
        std::size_t MaxInvocations;
    };

    enum class EControlPhase
    {
        Preflight,
        Admission,
        MandatoryProperties,
        BeforeExecution,
        Boundary,
        Predicate,
        Branch,
        Limit,
        Body,
        Finalizer,
        AfterExecution
    };

    struct SControlFailure
    {
        EControlPhase Phase;
        std::error_code Error;
        std::size_t CompletedIterations;
        std::size_t CompletedInvocations;
        std::optional<bool> Branch;
        std::optional<SSequenceFailure> Child;
    };

    class ControlPlan;

    // Retains body states and the final child output. Borrowed contract metadata
    // and references inside native payloads keep their original lifetime rules.
    class ControlOutputs final
    {
    public:
        ControlOutputs(const ControlOutputs&) = delete;
        ControlOutputs& operator=(const ControlOutputs&) = delete;
        ControlOutputs& operator=(ControlOutputs&&) = delete;

        ControlOutputs(ControlOutputs&& other) noexcept
            : Owners_(std::move(other.Owners_)), Iterations_(std::exchange(other.Iterations_, 0)),
              Invocations_(std::exchange(other.Invocations_, 0)),
              Branch_(std::exchange(other.Branch_, std::nullopt))
        {
            other.Owners_.clear();
        }

        ~ControlOutputs()
        {
            // Later states may borrow earlier states.
            while (!Owners_.empty())
            {
                Owners_.pop_back();
            }
        }

        [[nodiscard]] contract::ArgumentSequenceView Arguments() const& noexcept
        {
            return Owners_.empty() ? contract::ArgumentSequenceView{} : Owners_.back().Arguments();
        }

        contract::ArgumentSequenceView Arguments() const&& = delete;

        [[nodiscard]] std::size_t CompletedIterations() const noexcept
        {
            return Iterations_;
        }

        [[nodiscard]] std::size_t CompletedInvocations() const noexcept
        {
            return Invocations_;
        }

        [[nodiscard]] std::optional<bool> SelectedBranch() const noexcept
        {
            return Branch_;
        }

    private:
        friend class ControlPlan;

        explicit ControlOutputs(std::size_t capacity)
        {
            Owners_.reserve(capacity);
        }

        std::vector<SequenceOutputs> Owners_;
        std::size_t Iterations_ = 0;
        std::size_t Invocations_ = 0;
        std::optional<bool> Branch_;
    };

    using ControlResult = std::expected<ControlOutputs, SControlFailure>;

    // Structured native IF/ELSE or pre-test WHILE. No nested control,
    // implicit scheduling, conversion or authority propagation.
    class ControlPlan final
    {
    public:
        ControlPlan(const ControlPlan&) noexcept = default;
        ControlPlan(ControlPlan&&) noexcept = default;
        ControlPlan& operator=(const ControlPlan&) = delete;
        ControlPlan& operator=(ControlPlan&&) = delete;

        [[nodiscard]] static TResult<ControlPlan>
        CreateConditional(contract::ContractView interface, SControlChild predicate,
                          SControlChild whenTrue, SControlChild whenFalse,
                          std::reference_wrapper<const information::NativeRepresentation> boolean,
                          std::size_t maxInvocations) noexcept
        {
            const ControlPlan plan{interface, predicate,           whenTrue, whenFalse,
                                   boolean,   {0, maxInvocations}, false};

            if (const auto checked = plan.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return plan;
        }

        [[nodiscard]] static TResult<ControlPlan>
        CreateRepetition(contract::ContractView interface, SControlChild predicate,
                         SControlChild body, SControlChild finalizer,
                         std::reference_wrapper<const information::NativeRepresentation> boolean,
                         SControlLimits limits) noexcept
        {
            const ControlPlan plan{interface, predicate, body, finalizer, boolean, limits, true};

            if (const auto checked = plan.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return plan;
        }

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (const auto checked = CheckContract(Interface_); !checked)
            {
                return checked;
            }

            for (const auto* child : {&Predicate_, &First_, &Second_})
            {
                if (const auto checked = child->Plan.get().CheckAssociations(); !checked)
                {
                    return checked;
                }

                const auto view = child->Plan.get().Interface();
                if (!view)
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }

                if (const auto checked = CheckContract(*view); !checked)
                {
                    return checked;
                }

                if (!CompositionDefinition::Covers(*Interface_.Declarations(),
                                                   *view->Declarations()))
                {
                    return Unsupported();
                }

                if (child->Policy.Admit == nullptr)
                {
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                }
            }

            const auto predicate = *Predicate_.Plan.get().Interface();
            const auto first = *First_.Plan.get().Interface();
            const auto second = *Second_.Plan.get().Interface();
            const auto inputs = Interface_.Signature().Inputs();
            const auto outputs = Interface_.Signature().Outputs();
            const auto condition = predicate.Signature().Outputs();
            const auto& boolean = Boolean_.get();

            if (!boolean.HasValue() || *boolean.NativeType() != typeid(bool) ||
                condition.size() != 1 || !condition.front().IsRequired() ||
                condition.front().Representation() != &boolean || !Pure(predicate) ||
                !SamePorts(inputs, predicate.Signature().Inputs()) ||
                !SamePorts(inputs, first.Signature().Inputs()) ||
                !SamePorts(inputs, second.Signature().Inputs()) ||
                !SamePorts(outputs, second.Signature().Outputs()))
            {
                return Unsupported();
            }

            // Pure here means declared effect/authority-free trusted native
            // behavior, not a sandbox or proof about arbitrary C++ callbacks.
            for (const auto& step : Predicate_.Plan.get().Steps())
            {
                const auto offered = step.Binding.get().Contribution().Contract();

                if (!offered || !Pure(step.Binding.get().RequestedContract()) || !Pure(*offered) ||
                    !std::holds_alternative<SNativeSequenceEndpoint>(step.Endpoint))
                {
                    return Unsupported();
                }
            }

            if (Repetition_)
            {
                for (const auto& input : inputs)
                {
                    if (!input.IsRequired())
                    {
                        return Unsupported();
                    }
                }

                if (!SamePorts(inputs, first.Signature().Outputs()))
                {
                    return Unsupported();
                }
            }
            else if (!SamePorts(outputs, first.Signature().Outputs()))
            {
                return Unsupported();
            }

            return CheckBudget();
        }

        [[nodiscard]] contract::ContractView Interface() const noexcept
        {
            return Interface_;
        }

        // Charge the conservative expanded child/block and leaf budgets.
        // Conditional alternatives are both charged, even though only one runs.
        [[nodiscard]] TResult<void> ChargeExpansion(std::size_t& activations,
                                                    std::size_t& invocations) const noexcept
        {
            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto charge = [](std::size_t& remaining, std::size_t count, std::size_t times)
            {
                if (count != 0 && times > remaining / count)
                {
                    return false;
                }
                remaining -= count * times;
                return true;
            };
            const auto child = [&](const SControlChild& selected, std::size_t times)
            {
                const auto nodes = selected.Plan.get().Steps().size();
                return charge(activations, 1, times) && charge(activations, nodes, times) &&
                       charge(invocations, nodes, times);
            };
            if (!child(Predicate_, Repetition_ ? Limits_.MaxIterations + 1 : 1) ||
                !child(First_, Repetition_ ? Limits_.MaxIterations : 1) || !child(Second_, 1))
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            return {};
        }

        [[nodiscard]] TResult<void> CheckScopes(SControlScopes scopes) const noexcept
        {
            if (const auto checked = Predicate_.Plan.get().CheckScopes(scopes.Predicate); !checked)
            {
                return checked;
            }
            if (const auto checked = First_.Plan.get().CheckScopes(scopes.First); !checked)
            {
                return checked;
            }
            return Second_.Plan.get().CheckScopes(scopes.Second);
        }

        [[nodiscard]] ControlResult Execute(contract::ArgumentSequenceView inputs,
                                            SControlPolicy policy,
                                            SSequenceControl control = {}) const
        {
            return ExecuteImpl(inputs, policy, control, std::nullopt);
        }

        [[nodiscard]] ControlResult ExecuteScoped(contract::ArgumentSequenceView inputs,
                                                  SControlPolicy policy, SControlScopes scopes,
                                                  SSequenceControl control = {}) const
        {
            return ExecuteImpl(inputs, policy, control, scopes);
        }

    private:
        friend class RecursiveExecution;
        [[nodiscard]] ControlResult ExecuteImpl(contract::ArgumentSequenceView inputs,
                                                SControlPolicy policy, SSequenceControl control,
                                                std::optional<SControlScopes> scopes,
                                                std::size_t* predicates = nullptr) const
        {
            using Phase = EControlPhase;
            if (const auto checked = CheckAssociations(); !checked)
            {
                return Fail(Phase::Preflight, checked.error(), 0, 0);
            }

            if (scopes)
            {
                if (const auto checked = CheckScopes(*scopes); !checked)
                {
                    return Fail(Phase::Preflight, checked.error(), 0, 0);
                }
            }

            if (inputs.size() > Interface_.Signature().Inputs().size())
            {
                return Fail(Phase::Preflight, std::make_error_code(std::errc::invalid_argument), 0,
                            0);
            }

            if (const auto checked =
                    contract::CheckInputs(Interface_.Signature(), inputs, policy.Arguments);
                !checked)
            {
                return Fail(Phase::Preflight, checked.error(), 0, 0);
            }

            if (policy.Admit == nullptr)
            {
                return Fail(Phase::Admission, std::make_error_code(std::errc::permission_denied), 0,
                            0);
            }

            if (const auto stopped = Boundary(control); !stopped)
            {
                return Fail(Phase::Boundary, stopped.error(), 0, 0);
            }

            // Capacity is bounded and checked before any callback. Child
            // invocations may allocate their own storage during execution.
            ControlOutputs result{Repetition_ ? Limits_.MaxIterations + 1 : 1};

            if (const auto admitted = policy.Admit(Interface_, inputs); !admitted)
            {
                return Failure(Phase::Admission, admitted.error(), result);
            }

            if (const auto checked = Interface_.CheckMandatoryProperties(policy.AssessProperty);
                !checked)
            {
                return Failure(Phase::MandatoryProperties, checked.error(), result);
            }

            if (const auto checked = Interface_.ValidateBefore(inputs, policy.Arguments); !checked)
            {
                return Failure(Phase::BeforeExecution, checked.error(), result);
            }

            auto state = inputs;
            const auto executeChild =
                [&](const SControlChild& child, SequenceAuthorityScopes selectedScopes)
            {
                if (scopes)
                {
                    return child.Plan.get().ExecuteScoped(state, child.Policy, selectedScopes,
                                                          control);
                }
                return child.Plan.get().Execute(state, child.Policy, control);
            };

            for (;;)
            {
                if (const auto stopped = Boundary(control); !stopped)
                {
                    return Failure(Phase::Boundary, stopped.error(), result);
                }

                bool decision = false;
                {
                    const auto evaluated = executeChild(
                        Predicate_, scopes ? scopes->Predicate : SequenceAuthorityScopes{});
                    if (!evaluated)
                    {
                        if (predicates)
                            *predicates += evaluated.error().CompletedNodes;
                        return ChildFailure(Phase::Predicate, evaluated.error(), result);
                    }

                    result.Invocations_ += Predicate_.Plan.get().Steps().size();
                    if (predicates)
                        *predicates += Predicate_.Plan.get().Steps().size();
                    const auto arguments = evaluated->Arguments();
                    const auto* value =
                        arguments.size() == 1 &&
                                arguments.front().Value.Association() == &Boolean_.get()
                            ? arguments.front().Value.NativeView().TryGet<bool>()
                            : nullptr;
                    if (value == nullptr)
                    {
                        return Failure(Phase::Predicate, make_error_code(EErrorCode::InvalidState),
                                       result);
                    }
                    decision = *value;
                }

                if (const auto stopped = Boundary(control); !stopped)
                {
                    return Failure(Phase::Boundary, stopped.error(), result);
                }

                if (!Repetition_)
                {
                    result.Branch_ = decision;
                    const auto& selected = decision ? First_ : Second_;
                    auto executed =
                        executeChild(selected, scopes ? (decision ? scopes->First : scopes->Second)
                                                      : SequenceAuthorityScopes{});
                    if (!executed)
                    {
                        return ChildFailure(Phase::Branch, executed.error(), result);
                    }
                    result.Invocations_ += selected.Plan.get().Steps().size();
                    result.Owners_.push_back(std::move(*executed));
                    break;
                }

                if (!decision)
                {
                    auto finalized =
                        executeChild(Second_, scopes ? scopes->Second : SequenceAuthorityScopes{});
                    if (!finalized)
                    {
                        return ChildFailure(Phase::Finalizer, finalized.error(), result);
                    }
                    result.Invocations_ += Second_.Plan.get().Steps().size();
                    result.Owners_.push_back(std::move(*finalized));
                    break;
                }

                if (result.Iterations_ == Limits_.MaxIterations)
                {
                    return Failure(Phase::Limit, std::make_error_code(std::errc::value_too_large),
                                   result);
                }

                auto executed =
                    executeChild(First_, scopes ? scopes->First : SequenceAuthorityScopes{});
                if (!executed)
                {
                    return ChildFailure(Phase::Body, executed.error(), result);
                }
                result.Invocations_ += First_.Plan.get().Steps().size();
                result.Owners_.push_back(std::move(*executed));
                ++result.Iterations_;
                state = result.Owners_.back().Arguments();
            }

            if (const auto stopped = Boundary(control); !stopped)
            {
                return Failure(Phase::Boundary, stopped.error(), result);
            }

            if (const auto checked =
                    Interface_.ValidateAfter(inputs, result.Arguments(), policy.Arguments);
                !checked)
            {
                return Failure(Phase::AfterExecution, checked.error(), result);
            }

            if (const auto stopped = Boundary(control); !stopped)
            {
                return Failure(Phase::Boundary, stopped.error(), result);
            }

            return result;
        }

        ControlPlan(contract::ContractView interface, SControlChild predicate, SControlChild first,
                    SControlChild second,
                    std::reference_wrapper<const information::NativeRepresentation> boolean,
                    SControlLimits limits, bool repetition) noexcept
            : Interface_(interface), Predicate_(predicate), First_(first), Second_(second),
              Boolean_(boolean), Limits_(limits), Repetition_(repetition)
        {
        }

        [[nodiscard]] static TResult<void> Unsupported() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        [[nodiscard]] static TResult<void> CheckContract(contract::ContractView view) noexcept
        {
            if (const auto checked = view.CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto* declarations = view.Declarations();
            if (declarations == nullptr ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
            {
                return Unsupported();
            }

            for (const auto& property : declarations->Properties())
            {
                if (!property.HasValue())
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }
            }

            for (const auto ports : {view.Signature().Inputs(), view.Signature().Outputs()})
            {
                for (const auto& port : ports)
                {
                    if (!port.HasValue() || !port.Representation()->HasValue())
                    {
                        return std::unexpected(make_error_code(EErrorCode::InvalidState));
                    }
                }
            }
            return {};
        }

        [[nodiscard]] static bool Pure(contract::ContractView view) noexcept
        {
            if (!CheckContract(view))
            {
                return false;
            }

            for (const auto& property : view.Declarations()->Properties())
            {
                if (property.Kind() != contract::EContractPropertyKind::Guarantee)
                {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] static bool
        SamePorts(std::span<const contract::InformationRequirement> left,
                  std::span<const contract::InformationRequirement> right) noexcept
        {
            if (left.size() != right.size())
            {
                return false;
            }

            for (const auto& port : left)
            {
                const auto found = std::ranges::find_if(
                    right,
                    [&](const auto& other)
                    {
                        return port.Name() == other.Name() &&
                               port.Representation() == other.Representation() &&
                               port.IsRequired() == other.IsRequired();
                    });
                if (found == right.end())
                {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] TResult<void> CheckBudget() const noexcept
        {
            const auto predicate = Predicate_.Plan.get().Steps().size();
            const auto first = First_.Plan.get().Steps().size();
            const auto second = Second_.Plan.get().Steps().size();
            auto remaining = Limits_.MaxInvocations;
            const auto charge = [&remaining](std::size_t count, std::size_t times)
            {
                if (count != 0 && times > remaining / count)
                {
                    return false;
                }
                remaining -= count * times;
                return true;
            };

            if (Repetition_)
            {
                if (Limits_.MaxIterations == std::numeric_limits<std::size_t>::max() ||
                    Limits_.MaxIterations + 1 > std::vector<SequenceOutputs>{}.max_size() ||
                    !charge(predicate, Limits_.MaxIterations + 1) ||
                    !charge(first, Limits_.MaxIterations) || !charge(second, 1))
                {
                    return std::unexpected(std::make_error_code(std::errc::value_too_large));
                }
            }
            else if (!charge(predicate, 1) || !charge(std::max(first, second), 1))
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            return {};
        }

        [[nodiscard]] static TResult<void> Boundary(const SSequenceControl& control) noexcept
        {
            if (control.Stop.stop_requested())
            {
                return std::unexpected(std::make_error_code(std::errc::operation_canceled));
            }
            if (execution::IsExpired(control.Deadline, execution::MonotonicClock::now()))
            {
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }
            return {};
        }

        [[nodiscard]] static std::unexpected<SControlFailure>
        Fail(EControlPhase phase, std::error_code error, std::size_t iterations,
             std::size_t invocations, std::optional<bool> branch = std::nullopt,
             std::optional<SSequenceFailure> child = std::nullopt) noexcept
        {
            return std::unexpected(
                SControlFailure{phase, error ? error : make_error_code(EErrorCode::InvalidState),
                                iterations, invocations, branch, child});
        }

        [[nodiscard]] static std::unexpected<SControlFailure>
        Failure(EControlPhase phase, std::error_code error, const ControlOutputs& result) noexcept
        {
            return Fail(phase, error, result.Iterations_, result.Invocations_, result.Branch_);
        }

        [[nodiscard]] static std::unexpected<SControlFailure>
        ChildFailure(EControlPhase phase, SSequenceFailure error,
                     const ControlOutputs& result) noexcept
        {
            return Fail(phase, error.Error, result.Iterations_,
                        result.Invocations_ + error.CompletedNodes, result.Branch_, error);
        }

        contract::ContractView Interface_;
        SControlChild Predicate_;
        SControlChild First_;
        SControlChild Second_;
        std::reference_wrapper<const information::NativeRepresentation> Boolean_;
        SControlLimits Limits_;
        bool Repetition_;
    };
} // namespace ue::composition
