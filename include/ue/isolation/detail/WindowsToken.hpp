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
// Win32 base types must precede the SID declarations.
#include <windows.h>

#include <sddl.h>
#endif

namespace ue::isolation::detail
{
#if defined(_WIN32)
    [[nodiscard]] inline std::error_code WindowsTokenError() noexcept
    {
        return {static_cast<int>(::GetLastError()), std::system_category()};
    }

    // Own a restricted primary source derived only from the current host.
    // Never request elevation, impersonate another identity or fall back.
    [[nodiscard]] inline TResult<void>
    PrepareWindowsLpacSource(HANDLE& result, const char** operation = nullptr) noexcept
    {
        const auto mark = [&](const char* name)
        {
            if (operation)
                *operation = name;
        };
        result = nullptr;
        struct OwnedToken
        {
            HANDLE Value = nullptr;
            ~OwnedToken()
            {
                if (Value)
                    ::CloseHandle(Value);
            }
        } host, restricted;
        constexpr DWORD access = TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY;
        mark("source.open");
        if (!::OpenProcessToken(::GetCurrentProcess(), access, &host.Value))
            return std::unexpected(WindowsTokenError());
        mark("source.restrict");
        if (!::CreateRestrictedToken(host.Value, LUA_TOKEN | DISABLE_MAX_PRIVILEGE, 0, nullptr, 0,
                                     nullptr, 0, nullptr, &restricted.Value))
            return std::unexpected(WindowsTokenError());
        mark("source.elevation");
        TOKEN_ELEVATION elevation{};
        DWORD size = 0;
        if (!::GetTokenInformation(restricted.Value, TokenElevation, &elevation,
                                   static_cast<DWORD>(sizeof(elevation)), &size))
            return std::unexpected(WindowsTokenError());
        if (elevation.TokenIsElevated)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        result = restricted.Value;
        restricted.Value = nullptr;
        mark(nullptr);
        return {};
    }

    // Exercise the real access-check semantics without impersonating the subject
    // or opening any resource. World grants the normal-token access; the second
    // ACE tests the restricted package access for the same right.
    [[nodiscard]] inline TResult<bool> ProbeWindowsToken(HANDLE token, PSID principal) noexcept
    {
        alignas(DWORD) std::array<std::byte, SECURITY_MAX_SID_SIZE> world{}, system{};
        DWORD worldSize = static_cast<DWORD>(world.size());
        DWORD systemSize = static_cast<DWORD>(system.size());
        if (!::CreateWellKnownSid(WinWorldSid, nullptr, world.data(), &worldSize) ||
            !::CreateWellKnownSid(WinLocalSystemSid, nullptr, system.data(), &systemSize))
            return std::unexpected(WindowsTokenError());

        constexpr DWORD right = 1;
        constexpr auto aclSize =
            sizeof(ACL) + 2 * (sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE);
        alignas(ACL) std::array<std::byte, aclSize> data{};
        auto* acl = reinterpret_cast<PACL>(data.data());
        if (!::InitializeAcl(acl, static_cast<DWORD>(data.size()), ACL_REVISION) ||
            !::AddAccessAllowedAce(acl, ACL_REVISION, right, world.data()) ||
            !::AddAccessAllowedAce(acl, ACL_REVISION, right, principal))
            return std::unexpected(WindowsTokenError());

        SECURITY_DESCRIPTOR descriptor{};
        if (!::InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) ||
            !::SetSecurityDescriptorOwner(&descriptor, system.data(), FALSE) ||
            !::SetSecurityDescriptorGroup(&descriptor, system.data(), FALSE) ||
            !::SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE))
            return std::unexpected(WindowsTokenError());

        GENERIC_MAPPING mapping{1, 2, 4, 7};
        PRIVILEGE_SET privileges{};
        DWORD length = static_cast<DWORD>(sizeof(privileges));
        DWORD granted = 0;
        BOOL allowed = FALSE;
        if (!::AccessCheck(&descriptor, token, right, &mapping, &privileges, &length, &granted,
                           &allowed))
            return std::unexpected(WindowsTokenError());
        if ((allowed && granted != right) || (!allowed && granted != 0))
            return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));
        return allowed != FALSE;
    }

    // Borrowed primary token with QUERY and DUPLICATE access, and valid SID.
    // Every native operation and expected access result must be established.
    [[nodiscard]] inline TResult<void>
    VerifyWindowsLpacToken(HANDLE token, PSID expectedSid,
                           const char** operation = nullptr) noexcept
    {
        if (!token || !expectedSid || !::IsValidSid(expectedSid))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));

        const auto mark = [&](const char* name)
        {
            if (operation)
                *operation = name;
        };
        const auto denied = std::make_error_code(std::errc::permission_denied);

        mark("token.type");
        TOKEN_TYPE type{};
        DWORD size = 0;
        if (!::GetTokenInformation(token, TokenType, &type, static_cast<DWORD>(sizeof(type)),
                                   &size))
            return std::unexpected(WindowsTokenError());
        if (type != TokenPrimary)
            return std::unexpected(denied);

        mark("token.appcontainer");
        DWORD appContainer = 0;
        if (!::GetTokenInformation(token, TokenIsAppContainer, &appContainer,
                                   static_cast<DWORD>(sizeof(appContainer)), &size))
            return std::unexpected(WindowsTokenError());
        if (!appContainer)
            return std::unexpected(denied);

        mark("token.package");
        alignas(TOKEN_APPCONTAINER_INFORMATION)
            std::array<std::byte, sizeof(TOKEN_APPCONTAINER_INFORMATION) + SECURITY_MAX_SID_SIZE>
                identity{};
        if (!::GetTokenInformation(token, TokenAppContainerSid, identity.data(),
                                   static_cast<DWORD>(identity.size()), &size))
            return std::unexpected(WindowsTokenError());
        const auto* information =
            reinterpret_cast<const TOKEN_APPCONTAINER_INFORMATION*>(identity.data());
        if (!information->TokenAppContainer ||
            !::EqualSid(information->TokenAppContainer, expectedSid))
            return std::unexpected(denied);

        mark("token.capabilities");
        TOKEN_GROUPS capabilities{};
        if (!::GetTokenInformation(token, TokenCapabilities, &capabilities,
                                   static_cast<DWORD>(sizeof(capabilities)), &size))
            return std::unexpected(WindowsTokenError());
        if (capabilities.GroupCount != 0)
            return std::unexpected(denied);

        mark("token.integrity");
        alignas(TOKEN_MANDATORY_LABEL)
            std::array<std::byte, sizeof(TOKEN_MANDATORY_LABEL) + SECURITY_MAX_SID_SIZE>
                label{};
        if (!::GetTokenInformation(token, TokenIntegrityLevel, label.data(),
                                   static_cast<DWORD>(label.size()), &size))
            return std::unexpected(WindowsTokenError());
        const auto* mandatory = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(label.data());
        const auto sid = mandatory->Label.Sid;
        if (!sid || !::IsValidSid(sid))
            return std::unexpected(denied);
        const auto count = *::GetSidSubAuthorityCount(sid);
        if (!count || *::GetSidSubAuthority(sid, count - 1) > SECURITY_MANDATORY_LOW_RID)
            return std::unexpected(denied);

        mark("token.elevation");
        TOKEN_ELEVATION elevation{};
        if (!::GetTokenInformation(token, TokenElevation, &elevation,
                                   static_cast<DWORD>(sizeof(elevation)), &size))
            return std::unexpected(WindowsTokenError());
        if (elevation.TokenIsElevated)
            return std::unexpected(denied);

        // TokenIsLessPrivilegedAppContainer has no documented successful
        // Win32 query contract. Establish the effective LPAC ACL distinction.
        struct Duplicate
        {
            HANDLE Value = nullptr;
            ~Duplicate()
            {
                if (Value)
                    ::CloseHandle(Value);
            }
        } duplicate;
        mark("token.duplicate");
        if (!::DuplicateToken(token, SecurityImpersonation, &duplicate.Value))
            return std::unexpected(WindowsTokenError());

        struct LocalSid
        {
            PSID Value = nullptr;
            ~LocalSid()
            {
                if (Value)
                    ::LocalFree(Value);
            }
        } aap, arap;
        mark("token.probe.sid");
        if (!::ConvertStringSidToSidW(L"S-1-15-2-1", &aap.Value) ||
            !::ConvertStringSidToSidW(L"S-1-15-2-2", &arap.Value))
            return std::unexpected(WindowsTokenError());

        mark("token.probe.package");
        const auto package = ProbeWindowsToken(duplicate.Value, expectedSid);
        if (!package)
            return std::unexpected(package.error());
        if (!*package)
            return std::unexpected(denied);

        mark("token.probe.aap");
        const auto ordinary = ProbeWindowsToken(duplicate.Value, aap.Value);
        if (!ordinary)
            return std::unexpected(ordinary.error());
        if (*ordinary)
            return std::unexpected(denied);

        mark("token.probe.arap");
        const auto restricted = ProbeWindowsToken(duplicate.Value, arap.Value);
        if (!restricted)
            return std::unexpected(restricted.error());
        if (!*restricted)
            return std::unexpected(denied);
        mark(nullptr);
        return {};
    }
#endif
} // namespace ue::isolation::detail
