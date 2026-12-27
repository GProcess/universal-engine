#pragma once

#include <ue/Version.hpp>
#include <ue/information/Identity.hpp>

namespace ue::host
{
    // Owned, transport-independent schema-1 fields. No executable associations.
    struct SRequest
    {
        information::ContributionId Contribution;
        SVersion ContributionVersion;
        information::ContractId Contract;
        SVersion ContractVersion;
        std::uint64_t Input = 0;
        std::uint32_t TimeoutMs = 0;
    };

    [[nodiscard]] TResult<SRequest> ParseRequest(std::string_view bytes) noexcept;
} // namespace ue::host
