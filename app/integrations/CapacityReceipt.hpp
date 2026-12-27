#pragma once

#include <ue/foundation/Result.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace ue::host::capacity
{
    // The deployment must independently establish exclusive trusted control of
    // the parent directory and authorize this exact target immediately before
    // calling. The function provides no-overwrite, not path or import trust.
    // Once creation occurs, a failed write or close can leave a partial receipt.
    // No implicit deletion, retry, rollback, or power-loss durability claim.
    inline TResult<void> WriteReceipt(const std::filesystem::path& target, std::uint64_t bytes)
    {
        if (!target.is_absolute() || target.filename() != "capacity-receipt.txt")
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        constexpr std::string_view prefix = "capacity_bytes=";
        std::array<char, 64> content{};
        std::ranges::copy(prefix, content.begin());
        const auto converted =
            std::to_chars(content.data() + prefix.size(), content.data() + content.size() - 1, bytes);
        if (converted.ec != std::errc{})
            return std::unexpected(std::make_error_code(converted.ec));
        *converted.ptr = '\n';
        const auto size = static_cast<std::size_t>(converted.ptr - content.data()) + 1;
#if defined(_WIN32)
        const HANDLE file = ::CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                          FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                                          nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return std::unexpected(std::error_code(static_cast<int>(::GetLastError()),
                                                   std::system_category()));
        DWORD written = 0;
        const BOOL ok = ::WriteFile(file, content.data(), static_cast<DWORD>(size), &written, nullptr);
        const auto error = ok ? std::error_code{} :
                                std::error_code(static_cast<int>(::GetLastError()),
                                                std::system_category());
        const BOOL closed = ::CloseHandle(file);
        if (error)
            return std::unexpected(error);
        if (!closed || written != size)
            return std::unexpected(std::make_error_code(std::errc::io_error));
#else
        const int file = ::open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                                0600);
        if (file < 0)
            return std::unexpected(std::error_code(errno, std::generic_category()));
        const auto written = ::write(file, content.data(), size);
        const auto error = written < 0 ? std::error_code(errno, std::generic_category())
                                       : std::error_code{};
        const int closed = ::close(file);
        if (error)
            return std::unexpected(error);
        if (closed != 0 || static_cast<std::size_t>(written) != size)
            return std::unexpected(std::make_error_code(std::errc::io_error));
#endif
        return {};
    }
} // namespace ue::host::capacity
