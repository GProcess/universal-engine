#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <expected>
#include <system_error>
#include <utility>

namespace ue::contract
{
    class ContractDescriptor final
    {
    public:
        ContractDescriptor(const ContractDescriptor&) = default;
        ContractDescriptor(ContractDescriptor&&) noexcept = default;

        ContractDescriptor& operator=(const ContractDescriptor&) = delete;
        ContractDescriptor& operator=(ContractDescriptor&&) = delete;

        [[nodiscard]] static TResult<ContractDescriptor> Create(information::ContractId id,
                                                                SVersion version)
        {
            if (!id.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return ContractDescriptor{std::move(id), version};
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Id_.HasValue();
        }

        [[nodiscard]] const information::ContractId& Id() const& noexcept
        {
            return Id_;
        }

        const information::ContractId& Id() const&& = delete;

        [[nodiscard]] SVersion Version() const noexcept
        {
            return Version_;
        }

    private:
        ContractDescriptor(information::ContractId id, SVersion version) noexcept
            : Id_(std::move(id)), Version_(version)
        {
        }

        information::ContractId Id_;
        SVersion Version_;
    };
} // namespace ue::contract
