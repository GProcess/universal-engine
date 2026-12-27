#pragma once

#include <ue/Version.hpp>
#include <ue/information/Identity.hpp>

namespace ue::host
{
    // Private identity, distinct from contribution and contract identities.
    struct SPlanIdTag;
    using PlanId = information::detail::TQualifiedId<SPlanIdTag>;

    // Owned schema-1 run data, independent of the reusable plan and deployment.
    struct SCompositionRequest
    {
        PlanId Plan;
        SVersion PlanVersion;
        std::uint64_t Input = 0;
        std::uint32_t TimeoutMs = 0;
    };

    [[nodiscard]] TResult<SCompositionRequest>
    ParseCompositionRequest(std::string_view bytes) noexcept;
} // namespace ue::host
