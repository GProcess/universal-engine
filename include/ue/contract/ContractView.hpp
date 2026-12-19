#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <expected>
#include <functional>
#include <optional>
#include <system_error>

namespace ue::contract
{
    struct SContractFacets
    {
        std::optional<std::reference_wrapper<const ContractConditions>> Conditions = std::nullopt;

        std::optional<std::reference_wrapper<const ContractDeclarations>> Declarations =
            std::nullopt;
    };

    // Optional composition for signature-based contracts. All associations are borrowed.
    class ContractView final
    {
    public:
        [[nodiscard]] static TResult<ContractView>
        Create(std::reference_wrapper<const ContractSignature> signature,
               SContractFacets facets = {}) noexcept
        {
            const ContractView view{signature.get(),
                                    facets.Conditions ? &facets.Conditions->get() : nullptr,
                                    facets.Declarations ? &facets.Declarations->get() : nullptr};

            if (!view.CheckAssociations())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return view;
        }

        [[nodiscard]] const ContractSignature& Signature() const noexcept
        {
            return *Signature_;
        }

        [[nodiscard]] const ContractConditions* Conditions() const noexcept
        {
            return Conditions_;
        }

        [[nodiscard]] const ContractDeclarations* Declarations() const noexcept
        {
            return Declarations_;
        }

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (!Signature_->HasValue() ||
                (Conditions_ != nullptr &&
                 (!Conditions_->HasValue() || Conditions_->Signature() != Signature_)) ||
                (Declarations_ != nullptr &&
                 (!Declarations_->HasValue() ||
                  Declarations_->Descriptor() != &Signature_->Descriptor())))
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            return {};
        }

        // This checks declarations only, not authority or execution.
        [[nodiscard]] TResult<void>
        CheckMandatoryProperties(PropertyAssessmentOperation assess = nullptr) const
        {
            const auto checked = CheckAssociations();

            if (!checked)
            {
                return checked;
            }

            if (Declarations_ == nullptr)
            {
                return {};
            }

            return Declarations_->CheckMandatoryProperties(assess);
        }

        // Argument and condition validation is independent of property assessment.
        [[nodiscard]] TResult<void> ValidateBefore(ArgumentSequenceView inputs,
                                                   SArgumentValidationPolicy policy = {}) const
        {
            const auto checked = CheckAssociations();

            if (!checked)
            {
                return checked;
            }

            if (Conditions_ != nullptr)
            {
                return Conditions_->ValidateBefore(inputs, policy);
            }

            return ValidateInputs(*Signature_, inputs, policy);
        }

        [[nodiscard]] TResult<void> ValidateAfter(ArgumentSequenceView inputs,
                                                  ArgumentSequenceView outputs,
                                                  SArgumentValidationPolicy policy = {}) const
        {
            const auto checked = CheckAssociations();

            if (!checked)
            {
                return checked;
            }

            if (Conditions_ != nullptr)
            {
                return Conditions_->ValidateAfter(inputs, outputs, policy);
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

            return detail::ValidateContents(outputs);
        }

    private:
        ContractView(const ContractSignature& signature, const ContractConditions* conditions,
                     const ContractDeclarations* declarations) noexcept
            : Signature_(&signature), Conditions_(conditions), Declarations_(declarations)
        {
        }

        const ContractSignature* Signature_;
        const ContractConditions* Conditions_;
        const ContractDeclarations* Declarations_;
    };
} // namespace ue::contract
