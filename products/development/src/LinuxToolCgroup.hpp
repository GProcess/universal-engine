#pragma once

#include <ue/foundation/Result.hpp>

#if defined(__linux__)
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <fcntl.h>
#include <filesystem>
#include <linux/magic.h>
#include <string_view>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <utility>

namespace ue::development::detail
{
    namespace linux_cgroup
    {
        [[nodiscard]] inline std::error_code NativeError() noexcept
        {
            return {errno, std::generic_category()};
        }
        [[nodiscard]] inline std::error_code Refused() noexcept
        {
            return std::make_error_code(std::errc::operation_not_permitted);
        }
        [[nodiscard]] inline std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }

        class Fd final
        {
        public:
            explicit Fd(int fd = -1) noexcept : Value_(fd)
            {
            }
            Fd(const Fd&) = delete;
            Fd& operator=(const Fd&) = delete;
            Fd(Fd&& other) noexcept : Value_(std::exchange(other.Value_, -1))
            {
            }
            Fd& operator=(Fd&&) = delete;
            ~Fd()
            {
                if (Value_ >= 0)
                    (void)::close(Value_);
            }
            [[nodiscard]] int Get() const noexcept
            {
                return Value_;
            }
            [[nodiscard]] bool Valid() const noexcept
            {
                return Value_ >= 0;
            }

        private:
            int Value_;
        };

        struct SControlText
        {
            std::array<char, 4096> Bytes{};
            std::size_t Size = 0;
            [[nodiscard]] std::string_view View() const& noexcept
            {
                return {Bytes.data(), Size};
            }
            std::string_view View() const&& = delete;
        };

        [[nodiscard]] inline TResult<SControlText> Read(int directory, const char* name) noexcept
        {
            const Fd file{::openat(directory, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
            if (!file.Valid())
                return std::unexpected(NativeError());
            SControlText result;
            while (result.Size < result.Bytes.size())
            {
                const auto count = ::read(file.Get(), result.Bytes.data() + result.Size,
                                          result.Bytes.size() - result.Size);
                if (count < 0)
                    return std::unexpected(NativeError());
                if (count == 0)
                    return result;
                result.Size += static_cast<std::size_t>(count);
            }
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }

        [[nodiscard]] inline TResult<std::uint64_t> Number(std::string_view text) noexcept
        {
            if (text.ends_with('\n'))
                text.remove_suffix(1);
            if (text.empty())
                return std::unexpected(Invalid());
            std::uint64_t value = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
                return std::unexpected(Invalid());
            return value;
        }

        // Read one exact key, rejecting missing or ambiguous observations.
        [[nodiscard]] inline TResult<std::uint64_t> Field(std::string_view text,
                                                          std::string_view key) noexcept
        {
            bool found = false;
            std::uint64_t value = 0;
            while (!text.empty())
            {
                const auto end = text.find('\n');
                if (end == text.npos)
                    return std::unexpected(Invalid());
                const auto line = text.substr(0, end);
                text.remove_prefix(end + 1);
                const auto separator = line.find(' ');
                if (separator == line.npos || separator == 0)
                    return std::unexpected(Invalid());
                if (line.substr(0, separator) != key)
                    continue;
                const auto parsed = Number(line.substr(separator + 1));
                if (found || !parsed)
                    return std::unexpected(Invalid());
                found = true;
                value = *parsed;
            }
            if (!found)
                return std::unexpected(Invalid());
            return value;
        }
    } // namespace linux_cgroup

    using LinuxCgroupIdentity = std::array<std::uint64_t, 2>;

    // Supplied by trusted host provisioning, not by an ordinary tool caller.
    // The host must establish exclusive use, stable identity, no migration
    // or controller mutation by tools/descendants, and no external entrants.
    // A writable delegated cgroup alone does NOT prove these properties.
    using LinuxCgroupAttestation = bool (*)(void*, const LinuxCgroupIdentity&) noexcept;

    struct SLinuxCgroupPolicy
    {
        void* Context = nullptr;
        LinuxCgroupAttestation Attest = nullptr;
    };

    // Borrows a pre-provisioned exclusive leaf; never creates, migrates,
    // reconfigures or deletes a host cgroup. Only an internal supervisor may
    // use its descriptor for CLONE_INTO_CGROUP, after final revalidation.
    class LinuxToolCgroup final
    {
    public:
        LinuxToolCgroup(const LinuxToolCgroup&) = delete;
        LinuxToolCgroup& operator=(const LinuxToolCgroup&) = delete;
        LinuxToolCgroup(LinuxToolCgroup&&) noexcept = default;
        LinuxToolCgroup& operator=(LinuxToolCgroup&&) = delete;

        [[nodiscard]] static TResult<LinuxToolCgroup> Open(const std::filesystem::path& path,
                                                           LinuxCgroupIdentity expected,
                                                           std::uint32_t limit,
                                                           SLinuxCgroupPolicy policy) noexcept
        {
            using namespace linux_cgroup;
            if (!policy.Attest || limit == 0 || !path.is_absolute() ||
                path.native().find('\0') != std::string::npos)
                return std::unexpected(Invalid());
            if (!policy.Attest(policy.Context, expected))
                return std::unexpected(Refused());
            Fd directory{::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)};
            if (!directory.Valid())
                return std::unexpected(NativeError());
            struct statfs fs{};
            struct statvfs mount{};
            struct stat identity{};
            if (::fstatfs(directory.Get(), &fs) != 0 || ::fstatvfs(directory.Get(), &mount) != 0 ||
                ::fstat(directory.Get(), &identity) != 0)
                return std::unexpected(NativeError());
            const LinuxCgroupIdentity actual{static_cast<std::uint64_t>(identity.st_dev),
                                             static_cast<std::uint64_t>(identity.st_ino)};
            if (fs.f_type != CGROUP2_SUPER_MAGIC || (mount.f_flag & ST_RDONLY) != 0 ||
                actual != expected)
                return std::unexpected(Refused());
            Fd kill{::openat(directory.Get(), "cgroup.kill", O_WRONLY | O_CLOEXEC | O_NOFOLLOW)};
            if (!kill.Valid())
                return std::unexpected(NativeError());
            LinuxToolCgroup group{std::move(directory), std::move(kill), expected, limit};
            const auto checked = group.VerifyEmpty(policy);
            if (!checked)
                return std::unexpected(checked.error());
            return group;
        }

        [[nodiscard]] TResult<bool> Empty() const noexcept
        {
            using namespace linux_cgroup;
            const auto events = Read(Directory_.Get(), "cgroup.events");
            if (!events)
                return std::unexpected(events.error());
            const auto populated = Field(events->View(), "populated");
            if (!populated || *populated > 1)
                return std::unexpected(Invalid());
            return *populated == 0;
        }

        [[nodiscard]] TResult<void> VerifyEmpty(SLinuxCgroupPolicy policy) const noexcept
        {
            using namespace linux_cgroup;
            if (Created_ || !Directory_.Valid() || !Kill_.Valid() || !policy.Attest ||
                !policy.Attest(policy.Context, Identity_))
                return std::unexpected(Refused());
            const auto type = Read(Directory_.Get(), "cgroup.type");
            const auto limits = Read(Directory_.Get(), "pids.max");
            const auto current = Read(Directory_.Get(), "pids.current");
            const auto events = Read(Directory_.Get(), "cgroup.events");
            const auto stat = Read(Directory_.Get(), "cgroup.stat");
            if (!type || !limits || !current || !events || !stat)
                return std::unexpected(Refused());
            const auto maximum = Number(limits->View());
            const auto count = Number(current->View());
            const auto populated = Field(events->View(), "populated");
            const auto frozen = Field(events->View(), "frozen");
            const auto descendants = Field(stat->View(), "nr_descendants");
            if (type->View() != "domain\n" || !maximum || *maximum != Limit_ || !count ||
                *count != 0 || !populated || *populated != 0 || !frozen || *frozen != 0 ||
                !descendants || *descendants != 0 || !policy.Attest(policy.Context, Identity_))
                return std::unexpected(Refused());
            return {};
        }

        // The atomic clone has returned, but the child is still waiting on its
        // private gate. Verify the actual leader and single task before release.
        [[nodiscard]] TResult<void> VerifyInitialProcess(std::uint32_t pid) const noexcept
        {
            using namespace linux_cgroup;
            if (!Created_ || pid == 0)
                return std::unexpected(Refused());
            const auto leaders = Read(Directory_.Get(), "cgroup.procs");
            const auto current = Read(Directory_.Get(), "pids.current");
            const auto limit = Read(Directory_.Get(), "pids.max");
            const auto empty = Empty();
            if (!leaders || !current || !limit || !empty)
                return std::unexpected(Refused());
            const auto leader = Number(leaders->View());
            const auto count = Number(current->View());
            const auto maximum = Number(limit->View());
            if (!leader || *leader != pid || !count || *count != 1 || !maximum ||
                *maximum != Limit_ || *empty)
                return std::unexpected(Refused());
            return {};
        }

        [[nodiscard]] int CreationFd() const noexcept
        {
            return Directory_.Get();
        }

        // The supervisor marks successful native creation before allowing
        // termination. Never write cgroup.kill on a precreation refusal.
        void MarkCreated() noexcept
        {
            Created_ = true;
        }
        [[nodiscard]] TResult<void> Terminate() noexcept
        {
            using namespace linux_cgroup;
            if (!Created_ || !Kill_.Valid())
                return std::unexpected(Refused());
            // cgroup.kill is not a completion receipt; check Empty separately.
            const auto written = ::write(Kill_.Get(), "1", 1);
            if (written < 0)
                return std::unexpected(NativeError());
            if (written != 1)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return {};
        }

    private:
        LinuxToolCgroup(linux_cgroup::Fd directory, linux_cgroup::Fd kill,
                        LinuxCgroupIdentity identity, std::uint32_t limit) noexcept
            : Directory_(std::move(directory)), Kill_(std::move(kill)), Identity_(identity),
              Limit_(limit)
        {
        }
        linux_cgroup::Fd Directory_;
        linux_cgroup::Fd Kill_;
        LinuxCgroupIdentity Identity_;
        std::uint32_t Limit_;
        bool Created_ = false;
    };
} // namespace ue::development::detail
#endif
