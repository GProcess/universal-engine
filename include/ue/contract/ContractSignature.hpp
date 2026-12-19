#pragma once

#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::contract
{
    class ContractSignature final
    {
    public:
        ContractSignature(const ContractSignature&) = default;

        ContractSignature(ContractSignature&&) noexcept = default;

        ContractSignature& operator=(const ContractSignature&) = delete;

        ContractSignature& operator=(ContractSignature&&) = delete;

        [[nodiscard]] static TResult<ContractSignature>
        Create(ContractDescriptor descriptor, std::vector<InformationRequirement> inputs,
               std::vector<InformationRequirement> outputs)
        {
            if (!descriptor.HasValue() || !IsValidSequence(inputs) || !IsValidSequence(outputs))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return ContractSignature{std::move(descriptor), std::move(inputs), std::move(outputs)};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Descriptor_.HasValue();
        }

        [[nodiscard]] const ContractDescriptor& Descriptor() const& noexcept
        {
            return Descriptor_;
        }

        const ContractDescriptor& Descriptor() const&& = delete;

        [[nodiscard]] std::span<const InformationRequirement> Inputs() const& noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return Inputs_;
        }

        std::span<const InformationRequirement> Inputs() const&& = delete;

        [[nodiscard]] std::span<const InformationRequirement> Outputs() const& noexcept
        {
            if (!HasValue())
            {
                return {};
            }

            return Outputs_;
        }

        std::span<const InformationRequirement> Outputs() const&& = delete;

        [[nodiscard]] const InformationRequirement* FindInput(std::string_view name) const& noexcept
        {
            return Find(Inputs(), name);
        }

        const InformationRequirement* FindInput(std::string_view) const&& = delete;

        [[nodiscard]] const InformationRequirement*
        FindOutput(std::string_view name) const& noexcept
        {
            return Find(Outputs(), name);
        }

        const InformationRequirement* FindOutput(std::string_view) const&& = delete;

    private:
        [[nodiscard]] static bool
        IsValidSequence(std::span<const InformationRequirement> requirements) noexcept
        {
            for (std::size_t i = 0; i < requirements.size(); ++i)
            {
                const auto& requirement = requirements[i];

                if (!requirement.HasValue() || !requirement.Representation()->HasValue())
                {
                    return false;
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (requirements[j].Name() == requirement.Name())
                    {
                        return false;
                    }
                }
            }

            return true;
        }

        [[nodiscard]] static const InformationRequirement*
        Find(std::span<const InformationRequirement> requirements, std::string_view name) noexcept
        {
            for (const auto& requirement : requirements)
            {
                if (requirement.Name() == name)
                {
                    return &requirement;
                }
            }

            return nullptr;
        }

        ContractSignature(ContractDescriptor descriptor, std::vector<InformationRequirement> inputs,
                          std::vector<InformationRequirement> outputs) noexcept
            : Descriptor_(std::move(descriptor)), Inputs_(std::move(inputs)),
              Outputs_(std::move(outputs))
        {
        }

        ContractDescriptor Descriptor_;

        std::vector<InformationRequirement> Inputs_;
        std::vector<InformationRequirement> Outputs_;
    };
} // namespace ue::contract
