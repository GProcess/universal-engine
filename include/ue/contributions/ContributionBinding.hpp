#pragma once

#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>

#include <expected>
#include <system_error>

namespace ue::contributions
{
    // A structural association only. Borrows stable definitions, not catalog entries.
    // Does not establish availability, mandatory property satisfaction or authority.
    class ContributionBinding final
    {
    public:
        ContributionBinding(const ContributionBinding&) noexcept = default;
        ContributionBinding(ContributionBinding&&) noexcept = default;

        ContributionBinding& operator=(const ContributionBinding&) = delete;
        ContributionBinding& operator=(ContributionBinding&&) = delete;

        [[nodiscard]] static TResult<ContributionBinding>
        Create(contract::ContractView requested, ContributionView contribution) noexcept
        {
            const ContributionBinding binding{requested, contribution};

            if (const auto checked = binding.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return binding;
        }

        [[nodiscard]] contract::ContractView RequestedContract() const noexcept
        {
            return Requested_;
        }

        [[nodiscard]] ContributionView Contribution() const noexcept
        {
            return Contribution_;
        }

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            const auto requested = contract::CompareContracts(Requested_, Requested_);

            if (!requested)
            {
                return std::unexpected(requested.error());
            }

            if (const auto checked = Contribution_.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            const auto offered = Contribution_.Contract();

            if (!offered)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            const auto comparison = contract::CompareContracts(Requested_, *offered);

            if (!comparison)
            {
                return std::unexpected(comparison.error());
            }

            if (comparison->DirectCompatibility != information::ECompatibility::Compatible)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            return {};
        }

    private:
        ContributionBinding(contract::ContractView requested,
                            ContributionView contribution) noexcept
            : Requested_(requested), Contribution_(contribution)
        {
        }

        contract::ContractView Requested_;
        ContributionView Contribution_;
    };
} // namespace ue::contributions
