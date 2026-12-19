#pragma once

#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <expected>
#include <functional>
#include <optional>
#include <system_error>

namespace ue::contributions
{
    // Borrows published definitions; copying the view does not copy their metadata.
    class ContributionView final
    {
    public:
        [[nodiscard]] static TResult<ContributionView>
        Create(std::reference_wrapper<const ContributionDescriptor> descriptor,
               std::optional<contract::ContractView> contract = std::nullopt) noexcept
        {
            const ContributionView view{descriptor.get(), contract};

            if (!view.CheckAssociations())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return view;
        }

        [[nodiscard]] const ContributionDescriptor& Descriptor() const noexcept
        {
            return *Descriptor_;
        }

        [[nodiscard]] std::optional<contract::ContractView> Contract() const noexcept
        {
            return Contract_;
        }

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (!Descriptor_->HasValue() || (Contract_ && !Contract_->CheckAssociations()))
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            return {};
        }

    private:
        ContributionView(const ContributionDescriptor& descriptor,
                         std::optional<contract::ContractView> contract) noexcept
            : Descriptor_(&descriptor), Contract_(contract)
        {
        }

        const ContributionDescriptor* Descriptor_;
        std::optional<contract::ContractView> Contract_;
    };
} // namespace ue::contributions
