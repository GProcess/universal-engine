#pragma once

#include <ue/extension/NativeLoadTypes.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// Win32 base types must precede the CNG declarations.
#include <windows.h>

#include <bcrypt.h>

#include <bit>
#include <memory>
#include <new>
#include <string>

namespace ue::extension::detail
{
    using NativeModuleHandle = HMODULE;
    using NativeFileHandle = HANDLE;
    inline const NativeFileHandle InvalidNativeFile = INVALID_HANDLE_VALUE;

    class NativeHandle final
    {
    public:
        explicit NativeHandle(HANDLE value = INVALID_HANDLE_VALUE) noexcept : Value_(value)
        {
        }
        ~NativeHandle()
        {
            if (Value_ != INVALID_HANDLE_VALUE)
                ::CloseHandle(Value_);
        }
        NativeHandle(const NativeHandle&) = delete;
        NativeHandle& operator=(const NativeHandle&) = delete;
        NativeHandle(NativeHandle&& other) noexcept : Value_(other.Release())
        {
        }
        NativeHandle& operator=(NativeHandle&& other) noexcept
        {
            if (this != &other)
            {
                if (Value_ != INVALID_HANDLE_VALUE)
                    ::CloseHandle(Value_);
                Value_ = other.Release();
            }
            return *this;
        }
        [[nodiscard]] HANDLE Get() const noexcept
        {
            return Value_;
        }
        [[nodiscard]] HANDLE Release() noexcept
        {
            return std::exchange(Value_, INVALID_HANDLE_VALUE);
        }

    private:
        HANDLE Value_;
    };

    struct SNativeHash
    {
        BCRYPT_ALG_HANDLE Algorithm = nullptr;
        BCRYPT_HASH_HANDLE Hash = nullptr;
        ~SNativeHash()
        {
            if (Hash)
                ::BCryptDestroyHash(Hash);
            if (Algorithm)
                ::BCryptCloseAlgorithmProvider(Algorithm, 0);
        }
        SNativeHash() = default;
        SNativeHash(const SNativeHash&) = delete;
        SNativeHash& operator=(const SNativeHash&) = delete;
    };

    class NativeFile final
    {
    public:
        NativeFile(NativeFile&&) noexcept = default;
        NativeFile& operator=(NativeFile&&) noexcept = default;

        [[nodiscard]] static std::expected<NativeFile, SNativeLoadFailure>
        Prepare(const std::filesystem::path& path) noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            try
            {
                NativeFile file;
                auto preferred = path;
                preferred.make_preferred();
                auto normalized = preferred.lexically_normal();
                if (preferred != normalized)
                    return std::unexpected(detail::NativeFailure(Preparation, InvalidPath));
                const auto& text = normalized.native();
                // Initial adapter: local absolute DOS drive path, no device/UNC/ADS.
                if (text.size() < 4 || text.size() >= 32760 ||
                    !((text[0] >= L'A' && text[0] <= L'Z') ||
                      (text[0] >= L'a' && text[0] <= L'z')) ||
                    text[1] != L':' || text[2] != L'\\' ||
                    text.find(L':', 2) != std::wstring::npos ||
                    text.find(L'\0') != std::wstring::npos ||
                    ::GetDriveTypeW(normalized.root_path().c_str()) != DRIVE_FIXED)
                    return std::unexpected(detail::NativeFailure(Preparation, InvalidPath));
                file.Path_ = std::move(normalized);
                file.File_ = Open(file.Path_.c_str());
                if (!file.HasValue())
                    return std::unexpected(WinFailure(Preparation, ProtectionUnavailable));
                if (!::GetFileInformationByHandle(file.File_.Get(), &file.Info_))
                    return std::unexpected(WinFailure(Preparation, ProtectionUnavailable));
                if (!Regular(file.File_.Get(), file.Info_))
                    return std::unexpected(detail::NativeFailure(Preparation, InvalidPath));
                const auto size = (static_cast<std::uint64_t>(file.Info_.nFileSizeHigh) << 32) |
                                  file.Info_.nFileSizeLow;
                if (size == 0 || size > MaxNativeArtifactBytes)
                    return std::unexpected(detail::NativeFailure(Preparation, ArtifactLimit));
                file.Size_ = static_cast<std::size_t>(size);

                // Reject aliases/reparse-path traversal when the final name is not
                // the supplied normalized DOS path. Host policy must protect its
                // ancestors and rule out pre-existing writable mappings.
                std::wstring canonical(32768, L'\0');
                const auto count = ::GetFinalPathNameByHandleW(
                    file.File_.Get(), canonical.data(), static_cast<DWORD>(canonical.size()),
                    FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
                if (count == 0)
                    return std::unexpected(WinFailure(Preparation, ProtectionUnavailable));
                if (count >= canonical.size())
                    return std::unexpected(
                        detail::NativeFailure(Preparation, ProtectionUnavailable));
                canonical.resize(count);
                constexpr std::wstring_view prefix = L"\\\\?\\";
                if (!canonical.starts_with(prefix) ||
                    ::CompareStringOrdinal(canonical.c_str() + prefix.size(), -1,
                                           file.Path_.c_str(), -1, TRUE) != CSTR_EQUAL)
                    return std::unexpected(
                        detail::NativeFailure(Preparation, ProtectionUnavailable));

                SNativeHash hash;
                auto code = ::BCryptOpenAlgorithmProvider(&hash.Algorithm, BCRYPT_SHA256_ALGORITHM,
                                                          nullptr, 0);
                if (code < 0)
                    return std::unexpected(CryptoFailure(code));
                code = ::BCryptCreateHash(hash.Algorithm, &hash.Hash, nullptr, 0, nullptr, 0, 0);
                if (code < 0)
                    return std::unexpected(CryptoFailure(code));
                auto buffer = std::make_unique<std::array<unsigned char, 16384>>();
                std::size_t remaining = file.Size_;
                while (remaining > 0)
                {
                    DWORD read = 0;
                    if (!::ReadFile(file.File_.Get(), buffer->data(),
                                    static_cast<DWORD>(std::min(buffer->size(), remaining)), &read,
                                    nullptr))
                        return std::unexpected(WinFailure(Integrity, NativeFailure));
                    if (read == 0)
                        return std::unexpected(
                            detail::NativeFailure(Integrity, ProtectionUnavailable));
                    code = ::BCryptHashData(hash.Hash, buffer->data(), read, 0);
                    if (code < 0)
                        return std::unexpected(CryptoFailure(code));
                    remaining -= read;
                }
                DigestBytes bytes{};
                code = ::BCryptFinishHash(hash.Hash, bytes.data(), static_cast<ULONG>(bytes.size()),
                                          0);
                if (code < 0)
                    return std::unexpected(CryptoFailure(code));
                file.Digest_ = ToHex(bytes);
                if (auto protection = file.Check(); !protection)
                    return std::unexpected(protection.error());
                return file;
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(detail::NativeFailure(Preparation, ResourceExhausted));
            }
            catch (const std::filesystem::filesystem_error& error)
            {
                return std::unexpected(
                    detail::NativeFailure(Preparation, InvalidPath, ENativeErrorDomain::Win32,
                                          static_cast<std::uint64_t>(error.code().value())));
            }
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return File_.Get() != INVALID_HANDLE_VALUE;
        }
        [[nodiscard]] std::size_t Size() const noexcept
        {
            return Size_;
        }
        [[nodiscard]] std::string_view Digest() const noexcept
        {
            return {Digest_.data(), Digest_.size()};
        }

        [[nodiscard]] std::expected<void, SNativeLoadFailure> Check() const noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            auto current = Open(Path_.c_str());
            if (current.Get() == INVALID_HANDLE_VALUE)
                return std::unexpected(WinFailure(Preparation, ProtectionUnavailable));
            BY_HANDLE_FILE_INFORMATION actual{};
            if (!::GetFileInformationByHandle(current.Get(), &actual))
                return std::unexpected(WinFailure(Preparation, ProtectionUnavailable));
            if (!Regular(current.Get(), actual) || !Same(actual, Info_))
                return std::unexpected(detail::NativeFailure(Preparation, ProtectionUnavailable));
            return {};
        }

        [[nodiscard]] std::expected<NativeModuleHandle, SNativeLoadFailure> Load() const noexcept
        {
            // No current-directory, user-directory or application-directory search flags.
            // Known DLLs, already-loaded imports and redirection still require host policy.
            auto module = ::LoadLibraryExW(Path_.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!module)
                return std::unexpected(
                    WinFailure(ENativeLoadPhase::Load, ENativeLoadReason::NativeFailure));
            return module;
        }

        [[nodiscard]] std::expected<ue_abi_extension_query_fn, SNativeLoadFailure>
        Query(NativeModuleHandle module) const noexcept
        {
            using enum ENativeLoadPhase;
            using enum ENativeLoadReason;
            // Diagnostic after native execution: this cannot undo constructor effects.
            std::unique_ptr<std::array<wchar_t, 32768>> loaded;
            try
            {
                loaded = std::make_unique<std::array<wchar_t, 32768>>();
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(detail::NativeFailure(Symbol, ResourceExhausted));
            }
            const auto count =
                ::GetModuleFileNameW(module, loaded->data(), static_cast<DWORD>(loaded->size()));
            if (count == 0)
                return std::unexpected(WinFailure(Symbol, ForeignModule));
            if (count >= loaded->size())
                return std::unexpected(detail::NativeFailure(Symbol, ForeignModule));
            auto actualFile = Open(loaded->data());
            BY_HANDLE_FILE_INFORMATION actual{};
            if (actualFile.Get() == INVALID_HANDLE_VALUE ||
                !::GetFileInformationByHandle(actualFile.Get(), &actual))
                return std::unexpected(WinFailure(Symbol, ForeignModule));
            if (!Same(actual, Info_))
                return std::unexpected(detail::NativeFailure(Symbol, ForeignModule));
            const auto symbol = ::GetProcAddress(module, "ue_extension_query");
            if (!symbol)
                return std::unexpected(WinFailure(Symbol, MissingSymbol));
            HMODULE owner = nullptr;
            if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      std::bit_cast<LPCWSTR>(symbol), &owner))
                return std::unexpected(WinFailure(Symbol, ForeignSymbol));
            if (owner != module)
                return std::unexpected(detail::NativeFailure(Symbol, ForeignSymbol));
            return std::bit_cast<ue_abi_extension_query_fn>(symbol);
        }

        [[nodiscard]] NativeFileHandle Release() noexcept
        {
            return File_.Release();
        }

    private:
        NativeFile() = default;
        static NativeHandle Open(const wchar_t* path) noexcept
        {
            return NativeHandle{
                ::CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
        }
        static bool Regular(HANDLE handle, const BY_HANDLE_FILE_INFORMATION& info) noexcept
        {
            return ::GetFileType(handle) == FILE_TYPE_DISK &&
                   (info.dwFileAttributes &
                    (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0;
        }
        static bool Same(const BY_HANDLE_FILE_INFORMATION& a,
                         const BY_HANDLE_FILE_INFORMATION& b) noexcept
        {
            return a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
                   a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow &&
                   a.nFileSizeHigh == b.nFileSizeHigh && a.nFileSizeLow == b.nFileSizeLow;
        }
        static SNativeLoadFailure WinFailure(ENativeLoadPhase phase,
                                             ENativeLoadReason reason) noexcept
        {
            return detail::NativeFailure(phase, reason, ENativeErrorDomain::Win32,
                                         ::GetLastError());
        }
        static SNativeLoadFailure CryptoFailure(NTSTATUS code) noexcept
        {
            return detail::NativeFailure(
                ENativeLoadPhase::Integrity, ENativeLoadReason::NativeFailure,
                ENativeErrorDomain::NtStatus, static_cast<std::uint32_t>(code));
        }
        NativeHandle File_;
        std::filesystem::path Path_;
        BY_HANDLE_FILE_INFORMATION Info_{};
        DigestText Digest_{};
        std::size_t Size_ = 0;
    };
} // namespace ue::extension::detail
