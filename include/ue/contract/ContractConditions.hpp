#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::contract
{
    enum class EConditionPhase
    {
        Precondition,
        Postcondition,
        Invariant
    };

    enum class EConditionStage
    {
        Before,
        After
    };

    struct SConditionContext
    {
        ArgumentSequenceView Inputs;
        ArgumentSequenceView Outputs;
        EConditionStage Stage;

        [[nodiscard]] const SNamedArgument* FindInput(std::string_view name) const noexcept
        {
            return Find(Inputs, name);
        }

        [[nodiscard]] const SNamedArgument* FindOutput(std::string_view name) const noexcept
        {
            return Find(Outputs, name);
        }

    private:
        [[nodiscard]] static const SNamedArgument* Find(ArgumentSequenceView arguments,
                                                        std::string_view name) noexcept
        {
            for (const auto& argument : arguments)
            {
                if (argument.Name == name)
                {
                    return &argument;
                }
            }

            return nullptr;
        }
    };

    using ConditionOperation = TResult<void> (*)(const SConditionContext&);

    class ContractCondition final
    {
    public:
        ContractCondition(const ContractCondition&) = default;

        ContractCondition(ContractCondition&& other) noexcept
            : Name_(std::move(other.Name_)), Operation_(std::exchange(other.Operation_, nullptr)),
              Phase_(other.Phase_)
        {
            other.Name_.clear();
        }

        ContractCondition& operator=(const ContractCondition&) = delete;
        ContractCondition& operator=(ContractCondition&&) = delete;

        [[nodiscard]] static TResult<ContractCondition>
        Create(std::string_view name, EConditionPhase phase, ConditionOperation operation)
        {
            if (!detail::IsCanonicalInformationName(name) || operation == nullptr ||
                (phase != EConditionPhase::Precondition &&
                 phase != EConditionPhase::Postcondition && phase != EConditionPhase::Invariant))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return ContractCondition{name, phase, operation};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return !Name_.empty() && Operation_ != nullptr;
        }

        [[nodiscard]] std::string_view Name() const& noexcept
        {
            return Name_;
        }

        std::string_view Name() const&& = delete;

        [[nodiscard]] EConditionPhase Phase() const noexcept
        {
            return Phase_;
        }

    private:
        friend class ContractConditions;

        ContractCondition(std::string_view name, EConditionPhase phase,
                          ConditionOperation operation)
            : Name_(name), Operation_(operation), Phase_(phase)
        {
        }

        std::string Name_;
        ConditionOperation Operation_;
        EConditionPhase Phase_;
    };

    class ContractConditions final
    {
    public:
        ContractConditions(const ContractConditions&) = default;

        ContractConditions(ContractConditions&& other) noexcept
            : Signature_(std::exchange(other.Signature_, nullptr)),
              Conditions_(std::move(other.Conditions_))
        {
        }

        ContractConditions& operator=(const ContractConditions&) = delete;
        ContractConditions& operator=(ContractConditions&&) = delete;

        [[nodiscard]] static TResult<ContractConditions>
        Create(std::reference_wrapper<const ContractSignature> signature,
               std::vector<ContractCondition> conditions)
        {
            if (!signature.get().HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            for (std::size_t i = 0; i < conditions.size(); ++i)
            {
                if (!conditions[i].HasValue())
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (conditions[j].Name() == conditions[i].Name())
                    {
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                    }
                }
            }

            return ContractConditions{signature.get(), std::move(conditions)};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Signature_ != nullptr;
        }

        [[nodiscard]] const ContractSignature* Signature() const noexcept
        {
            return Signature_;
        }

        [[nodiscard]] std::span<const ContractCondition> Conditions() const& noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return Conditions_;
        }

        std::span<const ContractCondition> Conditions() const&& = delete;

        [[nodiscard]] TResult<void> ValidateBefore(ArgumentSequenceView inputs,
                                                   SArgumentValidationPolicy policy = {}) const
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            const auto checked = CheckInputs(*Signature_, inputs, policy);

            if (!checked)
            {
                return checked;
            }

            const auto validated = detail::ValidateContents(inputs);

            if (!validated)
            {
                return validated;
            }

            return Evaluate({inputs, {}, EConditionStage::Before});
        }

        [[nodiscard]] TResult<void> ValidateAfter(ArgumentSequenceView inputs,
                                                  ArgumentSequenceView outputs,
                                                  SArgumentValidationPolicy policy = {}) const
        {
            if (!HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            const auto checkedInputs = CheckInputs(*Signature_, inputs, policy);

            if (!checkedInputs)
            {
                return checkedInputs;
            }

            const auto checkedOutputs = CheckOutputs(*Signature_, outputs, policy);

            if (!checkedOutputs)
            {
                return checkedOutputs;
            }

            const auto validatedInputs = detail::ValidateContents(inputs);

            if (!validatedInputs)
            {
                return validatedInputs;
            }

            const auto validatedOutputs = detail::ValidateContents(outputs);

            if (!validatedOutputs)
            {
                return validatedOutputs;
            }

            return Evaluate({inputs, outputs, EConditionStage::After});
        }

    private:
        [[nodiscard]] TResult<void> Evaluate(const SConditionContext& context) const
        {
            for (const auto& condition : Conditions_)
            {
                const auto phase = condition.Phase();

                if (phase != EConditionPhase::Invariant &&
                    !((phase == EConditionPhase::Precondition &&
                       context.Stage == EConditionStage::Before) ||
                      (phase == EConditionPhase::Postcondition &&
                       context.Stage == EConditionStage::After)))
                {
                    continue;
                }

                const auto result = condition.Operation_(context);

                if (!result)
                {
                    return result;
                }
            }

            return {};
        }

        ContractConditions(const ContractSignature& signature,
                           std::vector<ContractCondition> conditions) noexcept
            : Signature_(&signature), Conditions_(std::move(conditions))
        {
        }

        const ContractSignature* Signature_;
        std::vector<ContractCondition> Conditions_;
    };
} // namespace ue::contract
