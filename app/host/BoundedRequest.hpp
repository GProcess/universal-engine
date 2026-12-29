#pragma once

#include "BoundedEncoding.hpp"
#include "CompositionRequest.hpp"

#include <array>

namespace ue::host
{
    enum class EBoundedRoute
    {
        Native,
        External,
        Wasm
    };

    // Owned bytes, not a borrowed frame view. Association and live authority
    // are selected independently by the deployment before any activation.
    struct SBoundedInput
    {
        std::array<std::byte, interop::MaximumFrameSize> Bytes{};
        std::size_t Size = 0;

        [[nodiscard]] std::span<const std::byte> Frame() const noexcept
        {
            return Size <= Bytes.size() ? std::span{Bytes}.first(Size)
                                        : std::span<const std::byte>{};
        }
    };

    struct SBoundedRequest
    {
        EBoundedRoute Route = EBoundedRoute::Native;
        information::ContributionId Contribution;
        SVersion ContributionVersion;
        information::ContractId Contract;
        SVersion ContractVersion;
        SBoundedInput Input;
        std::uint32_t TimeoutMs = 0;
    };

    struct SBoundedCompositionRequest
    {
        PlanId Plan;
        SVersion PlanVersion;
        SBoundedInput Input;
        std::uint32_t TimeoutMs = 0;
    };

    [[nodiscard]] TResult<SBoundedRequest> ParseBoundedRequest(std::string_view bytes) noexcept;
    [[nodiscard]] TResult<SBoundedCompositionRequest>
    ParseBoundedCompositionRequest(std::string_view bytes) noexcept;
} // namespace ue::host
