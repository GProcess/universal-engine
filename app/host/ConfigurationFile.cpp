#include "Configuration.hpp"

#include "CompositionPlan.hpp"

#include <algorithm>
#include <array>
#include <expected>
#include <new>
#include <span>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#elif defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ue::host
{
    namespace
    {
#ifdef _WIN32
        using NativeHandle = HANDLE;
        const NativeHandle InvalidHandle = INVALID_HANDLE_VALUE;

        bool CloseNative(NativeHandle handle) noexcept
        {
            return CloseHandle(handle) != FALSE;
        }
#elif defined(__linux__)
        using NativeHandle = int;
        constexpr NativeHandle InvalidHandle = -1;

        bool CloseNative(NativeHandle handle) noexcept
        {
            // Linux releases the descriptor even on EINTR; do not retry close.
            return close(handle) == 0;
        }
#endif

#if defined(_WIN32) || defined(__linux__)
        class File final
        {
        public:
            explicit File(NativeHandle handle) noexcept : Handle_(handle)
            {
            }

            File(const File&) = delete;
            File& operator=(const File&) = delete;
            File& operator=(File&&) = delete;

            File(File&& other) noexcept : Handle_(std::exchange(other.Handle_, InvalidHandle))
            {
            }

            ~File()
            {
                if (Handle_ != InvalidHandle)
                {
                    static_cast<void>(CloseNative(Handle_));
                }
            }

            [[nodiscard]] NativeHandle Get() const noexcept
            {
                return Handle_;
            }

            [[nodiscard]] bool Close() noexcept
            {
                return CloseNative(std::exchange(Handle_, InvalidHandle));
            }

            [[nodiscard]] TResult<std::size_t> Read(std::span<char> buffer) const noexcept
            {
#ifdef _WIN32
                DWORD read = 0;

                if (!ReadFile(Handle_, buffer.data(), static_cast<DWORD>(buffer.size()), &read,
                              nullptr))
                {
                    return std::unexpected(std::make_error_code(std::errc::io_error));
                }

                return static_cast<std::size_t>(read);
#else
                ssize_t readBytes;
                do
                {
                    readBytes = read(Handle_, buffer.data(), buffer.size());
                } while (readBytes < 0 && errno == EINTR);

                if (readBytes < 0)
                {
                    return std::unexpected(std::make_error_code(std::errc::io_error));
                }

                return static_cast<std::size_t>(readBytes);
#endif
            }

        private:
            NativeHandle Handle_;
        };

#ifdef _WIN32
        bool IsLocalDrivePath(std::wstring_view path) noexcept
        {
            if (path.size() < 3 ||
                !((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) ||
                path[1] != L':' || (path[2] != L'\\' && path[2] != L'/') ||
                path.find(L':', 2) != std::wstring_view::npos)
            {
                return false;
            }

            const std::array<wchar_t, 4> root{path[0], L':', L'\\', L'\0'};
            const auto type = GetDriveTypeW(root.data());

            return type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_CDROM ||
                   type == DRIVE_RAMDISK;
        }
#endif

        TResult<File> OpenRegular(const std::filesystem::path& path)
        {
#ifdef _WIN32
            const auto full = std::filesystem::absolute(path);

            if (!IsLocalDrivePath(full.native()))
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            const auto handle = CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                            OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            if (handle == InvalidHandle)
            {
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }

            File file{handle};
            FILE_ATTRIBUTE_TAG_INFO attributes{};

            if (GetFileType(file.Get()) != FILE_TYPE_DISK ||
                !GetFileInformationByHandleEx(file.Get(), FileAttributeTagInfo, &attributes,
                                              static_cast<DWORD>(sizeof(attributes))) ||
                (attributes.FileAttributes &
                 (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT |
                  FILE_ATTRIBUTE_DEVICE)) != 0)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            constexpr DWORD flags = FILE_NAME_NORMALIZED | VOLUME_NAME_DOS;
            const auto length = GetFinalPathNameByHandleW(file.Get(), nullptr, 0, flags);
            if (length == 0 || length > 32768)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            std::wstring finalName(length, L'\0');
            const auto written =
                GetFinalPathNameByHandleW(file.Get(), finalName.data(), length, flags);
            if (written == 0 || written >= length)
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }

            const std::wstring_view finalPath{finalName.data(), written};
            if (!finalPath.starts_with(L"\\\\?\\") || !IsLocalDrivePath(finalPath.substr(4)))
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }
#else
            // Prevent a selected FIFO from waiting for a writer. The host
            // filesystem namespace remains a trusted environment.
            const auto handle = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
            if (handle < 0)
            {
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }

            File file{handle};
            struct stat attributes{};
            if (fstat(file.Get(), &attributes) != 0 || !S_ISREG(attributes.st_mode))
            {
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            }
#endif
            return file;
        }
#endif
    } // namespace

    TResult<std::string> ReadDocument(const std::filesystem::path& path, std::size_t limit) noexcept
    {
#if defined(_WIN32) || defined(__linux__)
        // Only saved plans use the larger read budget.
        if ((limit > MaximumDocumentBytes && limit != MaximumPlanBytes) || path.empty() ||
            path.native().find(std::filesystem::path::value_type{}) !=
                std::filesystem::path::string_type::npos)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        try
        {
            auto file = OpenRegular(path);
            if (!file)
            {
                return std::unexpected(file.error());
            }

            std::array<char, 4096> chunk{};
            std::string bytes;

            for (;;)
            {
                const auto remaining = limit + 1 - bytes.size();
                const auto read =
                    file->Read(std::span{chunk}.first(std::min(remaining, chunk.size())));
                if (!read)
                {
                    return std::unexpected(read.error());
                }

                if (*read == 0)
                {
                    break;
                }

                bytes.append(chunk.data(), *read);
                if (bytes.size() > limit)
                {
                    return std::unexpected(std::make_error_code(std::errc::file_too_large));
                }
            }

            if (!file->Close())
            {
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }

            return bytes;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (...)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }
#else
        static_cast<void>(path);
        return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
#endif
    }
    TResult<Configuration> ReadConfiguration(const std::filesystem::path& path) noexcept
    {
        const auto bytes = ReadDocument(path, MaximumDocumentBytes);
        if (!bytes)
            return std::unexpected(bytes.error());
        return ParseConfiguration(*bytes);
    }
} // namespace ue::host
