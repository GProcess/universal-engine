#pragma once

#include <ue/isolation/Admission.hpp>

namespace ue::isolation::detail
{
    // This is a conservative preflight, not a launch permit. The initial
    // native primitives do not establish any complete portable guarantee.
    [[nodiscard]] constexpr SIsolationCapabilities WindowsCapabilities() noexcept
    {
        return {ProfileV1, 0, 0};
    }

    [[nodiscard]] inline std::expected<void, SAdmissionFailure>
    CheckWindowsAdmission(SIsolationRequest request, SIsolationPolicy policy) noexcept
    {
        using enum EAdmissionPhase;
        using enum EAdmissionReason;

        if (const auto valid = Validate(request); !valid)
            return std::unexpected(valid.error());

        if (!policy.Authorize || !policy.Authorize(request, InitialAuthority, policy.Context))
            return Refuse(InitialAuthority, AuthorityDenied);

        const auto missing = request.Profile.Required & ~WindowsCapabilities().Supported;
        // Never translate partial job settings, token checks or monitored
        // consumption into the full profile's enforced-limits guarantee.
        return Refuse(Capability, MissingGuarantees, missing,
                      std::make_error_code(std::errc::not_supported));
    }
} // namespace ue::isolation::detail
