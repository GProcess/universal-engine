#pragma once

#include "ToolAdmission.hpp"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstring>

namespace ue::development::detail
{
    namespace windows_tool
    {
        [[nodiscard]] inline std::error_code NativeError() noexcept
        {
            return {static_cast<int>(GetLastError()), std::system_category()};
        }

        [[nodiscard]] inline std::error_code Denied() noexcept
        {
            return std::make_error_code(std::errc::permission_denied);
        }

        class FileOwner final
        {
        public:
            explicit FileOwner(HANDLE handle) noexcept : Handle_(handle)
            {
            }
            FileOwner(const FileOwner&) = delete;
            FileOwner& operator=(const FileOwner&) = delete;
            ~FileOwner()
            {
                if (Handle_ != INVALID_HANDLE_VALUE)
                    CloseHandle(Handle_);
            }
            [[nodiscard]] HANDLE Get() const noexcept
            {
                return Handle_;
            }

        private:
            HANDLE Handle_;
        };

        struct SSnapshot
        {
            std::array<std::uint64_t, 3> Identity{};
            std::uint64_t Size = 0;
            LONGLONG LastWrite = 0;
            LONGLONG Change = 0;
            LONGLONG Creation = 0;
            DWORD Attributes = 0;
            DWORD Links = 0;
            bool operator==(const SSnapshot&) const = default;
        };

        [[nodiscard]] inline bool ExactPath(HANDLE handle, const std::filesystem::path& path)
        {
            const auto required = GetFinalPathNameByHandleW(handle, nullptr, 0,
                                                            FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (required == 0 || required > 32768)
                return false;
            std::wstring actual(required, L'\0');
            const auto count = GetFinalPathNameByHandleW(handle, actual.data(), required,
                                                         FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (count == 0 || count >= required)
                return false;
            actual.resize(count);
            return actual == L"\\\\?\\" + path.native();
        }

        [[nodiscard]] inline TResult<SSnapshot> Snapshot(HANDLE handle)
        {
            if (GetFileType(handle) != FILE_TYPE_DISK)
                return std::unexpected(Denied());
            FILE_ID_INFO id{};
            FILE_BASIC_INFO basic{};
            FILE_STANDARD_INFO standard{};
            if (!GetFileInformationByHandleEx(handle, FileIdInfo, &id, sizeof(id)) ||
                !GetFileInformationByHandleEx(handle, FileBasicInfo, &basic, sizeof(basic)) ||
                !GetFileInformationByHandleEx(handle, FileStandardInfo, &standard,
                                              sizeof(standard)))
                return std::unexpected(NativeError());
            if (standard.Directory || standard.DeletePending || standard.EndOfFile.QuadPart <= 0 ||
                standard.NumberOfLinks == 0 ||
                (basic.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
                return std::unexpected(Denied());
            SSnapshot result;
            result.Identity[0] = id.VolumeSerialNumber;
            static_assert(sizeof(id.FileId.Identifier) == 16);
            std::memcpy(result.Identity.data() + 1, id.FileId.Identifier, 16);
            result.Size = static_cast<std::uint64_t>(standard.EndOfFile.QuadPart);
            result.LastWrite = basic.LastWriteTime.QuadPart;
            result.Change = basic.ChangeTime.QuadPart;
            result.Creation = basic.CreationTime.QuadPart;
            result.Attributes = basic.FileAttributes;
            result.Links = standard.NumberOfLinks;
            return result;
        }

        [[nodiscard]] inline bool ValidPath(const std::filesystem::path& path)
        {
            if (!LocalAbsoluteToolPath(path) || path.native().find(L'\0') != std::wstring::npos)
                return false;
            const auto root = path.root_path();
            if (root.native().size() != 3 || root.native()[2] != L'\\' ||
                GetDriveTypeW(root.c_str()) != DRIVE_FIXED)
                return false;
            for (const auto& part : path.relative_path())
            {
                const auto& text = part.native();
                if (text.empty() || text == L"." || text == L".." || text.back() == L'.' ||
                    text.back() == L' ' || text.find_first_of(L":/\\*?\"<>|") != text.npos ||
                    std::any_of(text.begin(), text.end(), [](wchar_t c) { return c < 32; }))
                    return false;
            }
            return true;
        }

        [[nodiscard]] inline HANDLE Open(const std::filesystem::path& path) noexcept
        {
            // No write/delete sharing; the handle itself is non-inheritable.
            return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        }
    } // namespace windows_tool

    // Trusted stable local namespace, including ancestry and loader, required.
    // The read handle denies ordinary competing writes/deletes while hashing.
    // A native read may block; the deadline is not a hard I/O timeout.
    // Hasher must be the approved streaming provider in production.
    template <typename Hasher>
    [[nodiscard]] TResult<SExecutableEvidence> InspectWindowsExecutable(const SToolRequest& request)
    {
        using namespace windows_tool;
        const auto timeout = std::make_error_code(std::errc::timed_out);
        const auto& path = request.Tool.Executable;
        if (!ValidPath(path))
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        const auto expired = [&request]
        { return execution::IsExpired(request.Deadline, execution::MonotonicClock::now()); };
        if (expired())
            return std::unexpected(timeout);
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
            return std::unexpected(NativeError());
        if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            return std::unexpected(Denied());

        const FileOwner file{Open(path)};
        if (file.Get() == INVALID_HANDLE_VALUE)
            return std::unexpected(NativeError());
        const auto initial = Snapshot(file.Get());
        if (!initial)
            return std::unexpected(initial.error());
        if (initial->Identity != request.Tool.Expected.Identity ||
            initial->Size != request.Tool.Expected.Size || !ExactPath(file.Get(), path))
            return std::unexpected(Denied());

        auto hash = Hasher::Create();
        if (!hash)
            return std::unexpected(hash.error());
        std::array<std::byte, 4096> buffer{};
        auto remaining = initial->Size;
        while (remaining != 0)
        {
            if (expired())
                return std::unexpected(timeout);
            const auto amount =
                static_cast<DWORD>(std::min(remaining, static_cast<std::uint64_t>(buffer.size())));
            DWORD read = 0;
            if (!ReadFile(file.Get(), buffer.data(), amount, &read, nullptr))
                return std::unexpected(NativeError());
            if (read == 0 || read > amount)
                return std::unexpected(Denied());
            const auto updated = hash->Update(std::span{buffer}.first(read));
            if (!updated)
                return std::unexpected(updated.error());
            remaining -= read;
        }
        auto digest = hash->Finish();
        if (!digest)
            return std::unexpected(digest.error());

        const auto finalFile = Snapshot(file.Get());
        if (!finalFile)
            return std::unexpected(finalFile.error());
        const FileOwner named{Open(path)};
        if (named.Get() == INVALID_HANDLE_VALUE)
            return std::unexpected(NativeError());
        const auto finalName = Snapshot(named.Get());
        if (!finalName)
            return std::unexpected(finalName.error());
        if (*initial != *finalFile || *initial != *finalName || !ExactPath(file.Get(), path) ||
            !ExactPath(named.Get(), path))
            return std::unexpected(Denied());
        if (expired())
            return std::unexpected(timeout);
        return SExecutableEvidence{initial->Identity, *digest, initial->Size};
    }
} // namespace ue::development::detail
#endif
