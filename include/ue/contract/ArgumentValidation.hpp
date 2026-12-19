#pragma once

#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/SemanticValue.hpp>

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>
#include <system_error>

namespace ue::contract
{
    struct SNamedArgument
    {
        std::string_view Name;
        information::SemanticValueView Value;
    };

    using ArgumentSequenceView = std::span<const SNamedArgument>;

    struct SArgumentValidationPolicy
    {
        bool RequireContentValidation = false;
    };

    namespace detail
    {
        [[nodiscard]] inline TResult<void>
        CheckArguments(std::span<const InformationRequirement> requirements,
                       ArgumentSequenceView arguments, SArgumentValidationPolicy policy) noexcept
        {
            for (const auto& requirement : requirements)
            {
                const auto* representation = requirement.Representation();

                if (representation == nullptr || !representation->HasValue())
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }
            }

            for (std::size_t i = 0; i < arguments.size(); ++i)
            {
                const auto& argument = arguments[i];

                const InformationRequirement* expected = nullptr;

                for (const auto& requirement : requirements)
                {
                    if (requirement.Name() == argument.Name)
                    {
                        expected = &requirement;
                        break;
                    }
                }

                if (expected == nullptr)
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (arguments[j].Name == argument.Name)
                    {
                        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                    }
                }

                const auto* representation = expected->Representation();

                if (argument.Value.Association() != representation ||
                    !representation->Matches(argument.Value.NativeView()))
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }

                if (policy.RequireContentValidation && !representation->CanValidate())
                {
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }
            }

            for (const auto& requirement : requirements)
            {
                if (!requirement.IsRequired())
                {
                    continue;
                }

                bool found = false;

                for (const auto& argument : arguments)
                {
                    if (argument.Name == requirement.Name())
                    {
                        found = true;
                        break;
                    }
                }

                if (!found)
                {
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                }
            }

            return {};
        }

        // Requires successful structural validation and stable borrowed objects.
        [[nodiscard]] inline TResult<void> ValidateContents(ArgumentSequenceView arguments)
        {
            for (const auto& argument : arguments)
            {
                if (argument.Value.Association()->CanValidate())
                {
                    const auto result = argument.Value.Validate();

                    if (!result)
                    {
                        return std::unexpected(result.error());
                    }
                }
            }

            return {};
        }
    } // namespace detail

    [[nodiscard]] inline TResult<void> CheckInputs(const ContractSignature& signature,
                                                   ArgumentSequenceView arguments,
                                                   SArgumentValidationPolicy policy = {}) noexcept
    {
        if (!signature.HasValue())
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        return detail::CheckArguments(signature.Inputs(), arguments, policy);
    }

    [[nodiscard]] inline TResult<void> CheckOutputs(const ContractSignature& signature,
                                                    ArgumentSequenceView arguments,
                                                    SArgumentValidationPolicy policy = {}) noexcept
    {
        if (!signature.HasValue())
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        return detail::CheckArguments(signature.Outputs(), arguments, policy);
    }

    [[nodiscard]] inline TResult<void> ValidateInputs(const ContractSignature& signature,
                                                      ArgumentSequenceView arguments,
                                                      SArgumentValidationPolicy policy = {})
    {
        const auto structure = CheckInputs(signature, arguments, policy);

        if (!structure)
        {
            return structure;
        }

        return detail::ValidateContents(arguments);
    }

    [[nodiscard]] inline TResult<void> ValidateOutputs(const ContractSignature& signature,
                                                       ArgumentSequenceView arguments,
                                                       SArgumentValidationPolicy policy = {})
    {
        const auto structure = CheckOutputs(signature, arguments, policy);

        if (!structure)
        {
            return structure;
        }

        return detail::ValidateContents(arguments);
    }
} // namespace ue::contract
