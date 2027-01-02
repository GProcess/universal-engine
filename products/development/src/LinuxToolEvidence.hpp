#pragma once

#include "ToolAdmission.hpp"

#if defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ue::development::detail
{
    [[nodiscard]] inline std::error_code ToolNativeError() noexcept
    {
        return {errno, std::generic_category()};
    }

    [[nodiscard]] inline bool SameExecutableSnapshot(const struct stat& a,
                                                     const struct stat& b) noexcept
    {
        return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_mode == b.st_mode &&
               a.st_size == b.st_size && a.st_mtim.tv_sec == b.st_mtim.tv_sec &&
               a.st_mtim.tv_nsec == b.st_mtim.tv_nsec && a.st_ctim.tv_sec == b.st_ctim.tv_sec &&
               a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
    }

    // Trusted stable local namespace required, including ancestry and loader.
    // Never open a known nonregular target. O_NOFOLLOW rejects final symlinks.
    // A native read can block; deadline checks are not a hard I/O timeout.
    // Hasher must be the approved streaming provider in production.
    template <typename Hasher>
    [[nodiscard]] TResult<SExecutableEvidence> InspectLinuxExecutable(const SToolRequest& request)
    {
        const auto denied = std::make_error_code(std::errc::permission_denied);
        const auto timeout = std::make_error_code(std::errc::timed_out);
        const auto& path = request.Tool.Executable;
        if (!path.is_absolute() || path.native().find('\0') != std::string::npos)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        const auto expired = [&request]
        { return execution::IsExpired(request.Deadline, execution::MonotonicClock::now()); };
        if (expired())
            return std::unexpected(timeout);
        struct stat named{};
        if (::lstat(path.c_str(), &named) != 0)
            return std::unexpected(ToolNativeError());
        if (!S_ISREG(named.st_mode) || named.st_size <= 0 ||
            static_cast<std::uint64_t>(named.st_size) != request.Tool.Expected.Size)
            return std::unexpected(denied);
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        if (fd < 0)
            return std::unexpected(ToolNativeError());
        struct SFileOwner
        {
            int Fd;
            ~SFileOwner()
            {
                ::close(Fd);
            }
        } owner{fd};
        struct stat opened{};
        if (::fstat(owner.Fd, &opened) != 0)
            return std::unexpected(ToolNativeError());
        if (!SameExecutableSnapshot(named, opened))
            return std::unexpected(denied);
        const std::array identity{static_cast<std::uint64_t>(opened.st_dev),
                                  static_cast<std::uint64_t>(opened.st_ino), std::uint64_t{0}};
        if (identity != request.Tool.Expected.Identity)
            return std::unexpected(denied);
        auto hash = Hasher::Create();
        if (!hash)
            return std::unexpected(hash.error());
        std::array<std::byte, 4096> buffer{};
        std::uint64_t remaining = request.Tool.Expected.Size;
        while (remaining != 0)
        {
            if (expired())
                return std::unexpected(timeout);
            const auto amount = static_cast<std::size_t>(
                std::min(remaining, static_cast<std::uint64_t>(buffer.size())));
            const auto count = ::read(owner.Fd, buffer.data(), amount);
            if (count < 0)
            {
                if (errno == EINTR)
                    continue;
                return std::unexpected(ToolNativeError());
            }
            if (count == 0 || static_cast<std::size_t>(count) > amount)
                return std::unexpected(denied);
            const auto readSize = static_cast<std::size_t>(count);
            const auto updated = hash->Update(std::span{buffer}.first(readSize));
            if (!updated)
                return std::unexpected(updated.error());
            remaining -= static_cast<std::uint64_t>(readSize);
        }
        auto digest = hash->Finish();
        if (!digest)
            return std::unexpected(digest.error());
        struct stat finalFile{};
        struct stat finalName{};
        if (::fstat(owner.Fd, &finalFile) != 0 || ::lstat(path.c_str(), &finalName) != 0)
            return std::unexpected(ToolNativeError());
        if (!SameExecutableSnapshot(opened, finalFile) ||
            !SameExecutableSnapshot(opened, finalName))
            return std::unexpected(denied);
        if (expired())
            return std::unexpected(timeout);
        return SExecutableEvidence{identity, *digest, request.Tool.Expected.Size};
    }
} // namespace ue::development::detail
#endif
