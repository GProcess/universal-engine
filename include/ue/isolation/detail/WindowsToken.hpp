#pragma once

#include <ue/foundation/Result.hpp>

#include <array>
#include <cstddef>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace ue::isolation::detail
{
#if defined(_WIN32)
    // Borrowed queryable primary token and valid, live expected SID storage.
    // These are partial native observations only; no full-profile evidence.
    [[nodiscard]] inline TResult<void> VerifyWindowsLpacToken(HANDLE token,
                                                             PSID expectedSid) noexcept
    {
        if (!token || !expectedSid || !::IsValidSid(expectedSid))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));

        const auto nativeError = []
        {
            return std::error_code{static_cast<int>(::GetLastError()), std::system_category()};
        };
        const auto denied = std::make_error_code(std::errc::permission_denied);

        TOKEN_TYPE type{};
        DWORD size = 0;
        if (!::GetTokenInformation(token, TokenType, &type, static_cast<DWORD>(sizeof(type)), &size))
            return std::unexpected(nativeError());
        if (type != TokenPrimary)
            return std::unexpected(denied);

        DWORD appContainer = 0;
        if (!::GetTokenInformation(token, TokenIsAppContainer, &appContainer,
                                   static_cast<DWORD>(sizeof(appContainer)), &size))
            return std::unexpected(nativeError());
        if (!appContainer)
            return std::unexpected(denied);

        DWORD lpac = 0;
        if (!::GetTokenInformation(token, TokenIsLessPrivilegedAppContainer, &lpac,
                                   static_cast<DWORD>(sizeof(lpac)), &size))
            return std::unexpected(nativeError());
        if (!lpac)
            return std::unexpected(denied);

        alignas(TOKEN_APPCONTAINER_INFORMATION)
            std::array<std::byte, sizeof(TOKEN_APPCONTAINER_INFORMATION) + SECURITY_MAX_SID_SIZE>
                identity{};
        if (!::GetTokenInformation(token, TokenAppContainerSid, identity.data(),
                                   static_cast<DWORD>(identity.size()), &size))
            return std::unexpected(nativeError());
        const auto* information =
            reinterpret_cast<const TOKEN_APPCONTAINER_INFORMATION*>(identity.data());
        if (!information->TokenAppContainer || !::EqualSid(information->TokenAppContainer,
                                                          expectedSid))
            return std::unexpected(denied);

        TOKEN_GROUPS capabilities{};
        if (!::GetTokenInformation(token, TokenCapabilities, &capabilities,
                                   static_cast<DWORD>(sizeof(capabilities)), &size))
            return std::unexpected(nativeError());
        if (capabilities.GroupCount != 0)
            return std::unexpected(denied);

        alignas(TOKEN_MANDATORY_LABEL)
            std::array<std::byte, sizeof(TOKEN_MANDATORY_LABEL) + SECURITY_MAX_SID_SIZE> label{};
        if (!::GetTokenInformation(token, TokenIntegrityLevel, label.data(),
                                   static_cast<DWORD>(label.size()), &size))
            return std::unexpected(nativeError());
        const auto* mandatory = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(label.data());
        const auto sid = mandatory->Label.Sid;
        if (!sid || !::IsValidSid(sid))
            return std::unexpected(denied);
        const auto count = *::GetSidSubAuthorityCount(sid);
        if (!count || *::GetSidSubAuthority(sid, count - 1) > SECURITY_MANDATORY_LOW_RID)
            return std::unexpected(denied);

        TOKEN_ELEVATION elevation{};
        if (!::GetTokenInformation(token, TokenElevation, &elevation,
                                   static_cast<DWORD>(sizeof(elevation)), &size))
            return std::unexpected(nativeError());
        if (elevation.TokenIsElevated)
            return std::unexpected(denied);
        return {};
    }
#endif
} // namespace ue::isolation::detail
