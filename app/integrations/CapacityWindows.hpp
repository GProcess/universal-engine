#pragma once

#include "CapacityApproval.hpp"

#include <ue/extension/NativeLoader.hpp>

#include <aclapi.h>
#include <knownfolders.h>
#include <sddl.h>
#include <shlobj.h>

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace ue::host::capacity
{
    namespace windows
    {
        using extension::detail::NativeFile;
        using extension::detail::NativeHandle;

        struct LocalDeleter
        {
            void operator()(void* value) const noexcept
            {
                ::LocalFree(value);
            }
        };

        inline std::string SidText(PSID sid)
        {
            LPWSTR text = nullptr;
            if (!sid || !::IsValidSid(sid) || !::ConvertSidToStringSidW(sid, &text))
                return {};
            const std::unique_ptr<wchar_t, LocalDeleter> owner{text};
            std::string result;
            for (; *text; ++text)
                result += static_cast<char>(*text);
            return result;
        }

        // A thread impersonating another principal must never borrow the
        // process owner's approval, including during an effect-time check.
        inline std::string Operator()
        {
            HANDLE raw = nullptr;
            if (::OpenThreadToken(::GetCurrentThread(), TOKEN_QUERY, TRUE, &raw))
            {
                ::CloseHandle(raw);
                return {};
            }
            if (::GetLastError() != ERROR_NO_TOKEN ||
                !::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &raw))
                return {};
            const NativeHandle token{raw};
            TOKEN_ELEVATION elevation{};
            DWORD size = 0;
            if (!::GetTokenInformation(token.Get(), TokenElevation, &elevation, sizeof(elevation),
                                       &size) ||
                elevation.TokenIsElevated)
                return {};
            alignas(TOKEN_USER)
                std::array<unsigned char, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE>
                    buffer{};
            if (!::GetTokenInformation(token.Get(), TokenUser, buffer.data(),
                                       static_cast<DWORD>(buffer.size()), &size))
                return {};
            return SidText(reinterpret_cast<const TOKEN_USER*>(buffer.data())->User.Sid);
        }

        inline bool Administrator(PSID sid)
        {
            // Local System, built-in Administrators and the Windows servicing
            // principal which owns the system Program Files directory.
            return sid && (::IsWellKnownSid(sid, WinLocalSystemSid) ||
                           ::IsWellKnownSid(sid, WinBuiltinAdministratorsSid) ||
                           SidText(sid) == "S-1-5-80-956008885-3418522649-1831038044-1853292631-"
                                           "2271478464");
        }

        enum class Role
        {
            Volume,
            Parent,
            Directory,
            File,
            Receipt
        };

        inline bool Access(HANDLE object, Role role, std::string_view user)
        {
            PSID owner = nullptr;
            PACL acl = nullptr;
            PSECURITY_DESCRIPTOR descriptor = nullptr;
            const auto code = ::GetSecurityInfo(
                object, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                &owner, nullptr, &acl, nullptr, &descriptor);
            const std::unique_ptr<void, LocalDeleter> storage{descriptor};
            if (code != ERROR_SUCCESS || !Administrator(owner) || !acl || !::IsValidAcl(acl))
                return false;

            bool create = false;
            for (DWORD i = 0; i < acl->AceCount; ++i)
            {
                void* raw = nullptr;
                if (!::GetAce(acl, i, &raw))
                    return false;
                const auto* header = static_cast<ACE_HEADER*>(raw);
                if (header->AceType == ACCESS_DENIED_ACE_TYPE)
                    continue;
                if (header->AceType != ACCESS_ALLOWED_ACE_TYPE)
                    return false;
                auto* entry = static_cast<ACCESS_ALLOWED_ACE*>(raw);
                PSID sid = &entry->SidStart;
                if (Administrator(sid))
                    continue;
                if (role != Role::Receipt && (header->AceFlags & INHERIT_ONLY_ACE))
                    continue;
                DWORD permitted = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;
                // Creating unrelated volume-root entries does not authorize
                // deleting, replacing or changing a protected ancestor.
                if (role == Role::Volume)
                    permitted |= FILE_ADD_SUBDIRECTORY | FILE_ADD_FILE;
                if (role == Role::Receipt)
                {
                    if (SidText(sid) != user)
                        return false;
                    if (header->AceFlags & INHERIT_ONLY_ACE)
                        continue;
                    permitted |= FILE_ADD_FILE;
                    create = create || (entry->Mask & FILE_ADD_FILE) != 0;
                }
                if (entry->Mask & ~permitted)
                    return false;
            }
            return role != Role::Receipt || create;
        }

        // Walk each component separately. Keep directory handles open until
        // command teardown to deny delete sharing across the entire traversal.
        inline NativeHandle Open(const std::filesystem::path& path, Role role,
                                 std::string_view user)
        {
            const bool file = role == Role::File;
            const DWORD flags =
                FILE_FLAG_OPEN_REPARSE_POINT | (file ? 0U : FILE_FLAG_BACKUP_SEMANTICS);
            const DWORD access = file ? GENERIC_READ : READ_CONTROL | FILE_READ_ATTRIBUTES;
            const DWORD sharing = file ? FILE_SHARE_READ : FILE_SHARE_READ | FILE_SHARE_WRITE;
            NativeHandle h{::CreateFileW(path.c_str(), access, sharing, nullptr, OPEN_EXISTING,
                                         flags, nullptr)};
            BY_HANDLE_FILE_INFORMATION info{};
            if (h.Get() == INVALID_HANDLE_VALUE || ::GetFileType(h.Get()) != FILE_TYPE_DISK ||
                !::GetFileInformationByHandle(h.Get(), &info) ||
                (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == file ||
                (file && info.nNumberOfLinks != 1) || !Access(h.Get(), role, user))
                return NativeHandle{};
            std::wstring name(32768, L'\0');
            const auto size = ::GetFinalPathNameByHandleW(h.Get(), name.data(),
                                                          static_cast<DWORD>(name.size()), 0);
            if (!size || size >= name.size() || !name.starts_with(L"\\\\?\\") ||
                ::CompareStringOrdinal(name.c_str() + 4, -1, path.c_str(), -1, TRUE) != CSTR_EQUAL)
                return NativeHandle{};
            return h;
        }

        inline std::filesystem::path ProgramFiles()
        {
            PWSTR raw = nullptr;
            const auto result = ::SHGetKnownFolderPath(FOLDERID_ProgramFilesX64,
                                                       KF_FLAG_DEFAULT_PATH, nullptr, &raw);
            const std::unique_ptr<wchar_t, decltype(&::CoTaskMemFree)> owner{raw, ::CoTaskMemFree};
            if (FAILED(result) || !raw)
                return {};
            const std::filesystem::path path{raw};
            if (!path.is_absolute() || path.parent_path() != path.root_path() ||
                path.root_name().native().size() != 2 || path.native()[1] != L':' ||
                ::GetDriveTypeW(path.root_path().c_str()) != DRIVE_FIXED)
                return {};
            std::array<wchar_t, 64> filesystem{};
            if (!::GetVolumeInformationW(path.root_path().c_str(), nullptr, 0, nullptr, nullptr,
                                         nullptr, filesystem.data(),
                                         static_cast<DWORD>(filesystem.size())) ||
                std::wstring_view{filesystem.data()} != L"NTFS")
                return {};
            return path;
        }
    } // namespace windows

    // Approval covers trusted startup, OS imports and drive mappings throughout
    // use. Handle checks alone cannot attest preloaded code or writable mappings.
    struct WindowsDeployment
    {
        using File = windows::NativeFile;
        using Handle = windows::NativeHandle;
        using Role = windows::Role;

        std::filesystem::path Directory;
        std::filesystem::path Module;
        std::filesystem::path Producer;
        std::filesystem::path Target;
        std::string User;
        std::array<Handle, 3> Parents;
        std::array<Handle, 4> Files;
        std::optional<File> Image;
        std::optional<File> Native;
        std::optional<File> External;
        Handle ReceiptDirectory;
        bool Receipt = false;

        bool Current() const noexcept
        {
            try
            {
                if (User.empty() || windows::Operator() != User || !Image || !Native || !External ||
                    !Image->Check() || !Native->Check() || !External->Check())
                    return false;
                if (!windows::Access(Parents[0].Get(), Role::Volume, User) ||
                    !windows::Access(Parents[1].Get(), Role::Parent, User) ||
                    !windows::Access(Parents[2].Get(), Role::Directory, User))
                    return false;
                for (const auto& file : Files)
                    if (!windows::Access(file.Get(), Role::File, User))
                        return false;
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        bool ReceiptAllowed() const noexcept
        {
            try
            {
                return Receipt && Current() && ReceiptDirectory.Get() != INVALID_HANDLE_VALUE &&
                       windows::Access(ReceiptDirectory.Get(), Role::Receipt, User);
            }
            catch (...)
            {
                return false;
            }
        }

        bool VerifyLaunch() const noexcept
        {
            const auto observed = File::Prepare(Producer);
            return observed && External && observed->Digest() == External->Digest() && Current();
        }

        const char* InitialRefusal(std::string_view native, std::string_view external)
        {
            const auto base = windows::ProgramFiles();
            User = windows::Operator();
            if (base.empty() || User.empty())
                return "environment";
            Directory = base / L"UniversalEngineCapacity";
            Module = Directory / L"ue_capacity_native.dll";
            Producer = Directory / L"ue_capacity_external.exe";
            Target = Directory / L"receipt" / L"capacity-receipt.txt";
            const auto host = Directory / L"universal-engine-capacity-host.exe";
            const auto manifest = Directory / L"deployment.approval";
            std::wstring running(32768, L'\0');
            const auto count =
                ::GetModuleFileNameW(nullptr, running.data(), static_cast<DWORD>(running.size()));
            if (!count || count >= running.size() ||
                ::CompareStringOrdinal(running.c_str(), -1, host.c_str(), -1, TRUE) != CSTR_EQUAL)
                return "image";

            Parents[0] = windows::Open(base.root_path(), Role::Volume, User);
            if (Parents[0].Get() == INVALID_HANDLE_VALUE)
                return "volume";
            Parents[1] = windows::Open(base, Role::Parent, User);
            if (Parents[1].Get() == INVALID_HANDLE_VALUE)
                return "parent";
            Parents[2] = windows::Open(Directory, Role::Directory, User);
            if (Parents[2].Get() == INVALID_HANDLE_VALUE)
                return "ancestry";
            Files[0] = windows::Open(host, Role::File, User);
            Files[1] = windows::Open(Module, Role::File, User);
            Files[2] = windows::Open(Producer, Role::File, User);
            Files[3] = windows::Open(manifest, Role::File, User);
            for (const auto& file : Files)
                if (file.Get() == INVALID_HANDLE_VALUE)
                    return "file";

            auto image = File::Prepare(host);
            auto module = File::Prepare(Module);
            auto child = File::Prepare(Producer);
            if (!image || !module || !child || module->Digest() != native ||
                child->Digest() != external)
                return "identity";

            std::array<char, MaxApprovalBytes + 1> bytes{};
            DWORD used = 0;
            LARGE_INTEGER length{};
            if (!::GetFileSizeEx(Files[3].Get(), &length) || length.QuadPart <= 0 ||
                length.QuadPart > static_cast<LONGLONG>(MaxApprovalBytes) ||
                !::ReadFile(Files[3].Get(), bytes.data(), static_cast<DWORD>(bytes.size()), &used,
                            nullptr) ||
                length.QuadPart != used)
                return "manifest";
            const auto approval =
                ReadApproval({bytes.data(), used},
                             {UE_CAPACITY_REVISION, image->Digest(), native, external, User});
            if (!approval)
                return "manifest";
            Image.emplace(std::move(*image));
            Native.emplace(std::move(*module));
            External.emplace(std::move(*child));
            Receipt = approval->Receipt;
            if (Receipt)
                ReceiptDirectory = windows::Open(Target.parent_path(), Role::Receipt, User);
            return Current() ? nullptr : "changed";
        }
    };
} // namespace ue::host::capacity
