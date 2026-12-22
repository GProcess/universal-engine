#pragma once

#include <ue/isolation/detail/LinuxImage.hpp>

#if defined(__linux__) && defined(__x86_64__)
#include <chrono>
#include <climits>
#include <csignal>
#include <linux/audit.h>
#include <linux/capability.h>
#include <linux/filter.h>
#include <linux/landlock.h>
#include <linux/sched.h>
#include <linux/seccomp.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>

namespace ue::isolation::detail
{
// The post-clone bootstrap must not enter the inherited allocator, loader
// or sanitizer runtime. Only this bounded trusted syscall path is excluded
// from instrumentation; the host and preparation/supervision remain checked.
#define UE_LINUX_BOOTSTRAP __attribute__((no_sanitize("address", "undefined")))

    UE_LINUX_BOOTSTRAP inline long LinuxRaw(long number, long a = 0, long b = 0, long c = 0,
                                            long d = 0, long e = 0, long f = 0) noexcept
    {
        __extension__ register long r10 __asm__("r10") = d;
        __extension__ register long r8 __asm__("r8") = e;
        __extension__ register long r9 __asm__("r9") = f;
        long result;
        __asm__ volatile("syscall"
                         : "=a"(result)
                         : "a"(number), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                         : "rcx", "r11", "memory");
        return result;
    }

    template <typename T> UE_LINUX_BOOTSTRAP inline long LinuxPointer(T* pointer) noexcept
    {
        return reinterpret_cast<long>(pointer);
    }

    UE_LINUX_BOOTSTRAP inline long LinuxUnprivileged() noexcept
    {
        uid_t realUser = 0, effectiveUser = 0, savedUser = 0;
        gid_t realGroup = 0, effectiveGroup = 0, savedGroup = 0;
        auto result = LinuxRaw(SYS_getresuid, LinuxPointer(&realUser), LinuxPointer(&effectiveUser),
                               LinuxPointer(&savedUser));
        if (result < 0)
            return result;
        result = LinuxRaw(SYS_getresgid, LinuxPointer(&realGroup), LinuxPointer(&effectiveGroup),
                          LinuxPointer(&savedGroup));
        if (result < 0)
            return result;
        if (!realUser || realUser != effectiveUser || realUser != savedUser || !realGroup ||
            realGroup != effectiveGroup || realGroup != savedGroup)
            return -EPERM;
        // A trusted host must not retain a distinct filesystem identity.
        if (LinuxRaw(SYS_setfsuid, -1) != realUser || LinuxRaw(SYS_setfsgid, -1) != realGroup)
            return -EPERM;
        __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
        __user_cap_data_struct caps[2]{};
        result = LinuxRaw(SYS_capget, LinuxPointer(&header), LinuxPointer(caps));
        if (result < 0)
            return result;
        for (const auto& cap : caps)
        {
            if (cap.effective || cap.permitted || cap.inheritable)
                return -EPERM;
        }
        return 0;
    }

    [[nodiscard]] inline std::error_code LinuxRawError(long result) noexcept
    {
        return {static_cast<int>(-result), std::generic_category()};
    }

    [[nodiscard]] inline TResult<void> CheckLinuxPreparationEnvironment(const char*& check) noexcept
    {
        check = "bootstrap.environment.identity";
        const auto identity = LinuxUnprivileged();
        if (identity < 0)
            return std::unexpected(LinuxRawError(identity));
        check = "bootstrap.environment.landlock";
        const auto abi =
            LinuxRaw(SYS_landlock_create_ruleset, 0, 0, LANDLOCK_CREATE_RULESET_VERSION);
        if (abi < 0)
            return std::unexpected(LinuxRawError(abi));
        if (abi < 3)
            return std::unexpected(std::make_error_code(std::errc::not_supported));
        check = "bootstrap.environment.seccomp_sizes";
        seccomp_notif_sizes sizes{};
        const auto size = LinuxRaw(SYS_seccomp, SECCOMP_GET_NOTIF_SIZES, 0, LinuxPointer(&sizes));
        if (size < 0)
            return std::unexpected(LinuxRawError(size));
        if (sizes.seccomp_notif != sizeof(seccomp_notif) ||
            sizes.seccomp_notif_resp != sizeof(seccomp_notif_resp) ||
            sizes.seccomp_data != sizeof(seccomp_data))
            return std::unexpected(std::make_error_code(std::errc::not_supported));
        check = "bootstrap.environment.sigchld";
        struct sigaction action{};
        if (::sigaction(SIGCHLD, nullptr, &action) != 0)
            return std::unexpected(LinuxImageError());
        if (action.sa_handler != SIG_DFL || (action.sa_flags & SA_NOCLDWAIT))
            return std::unexpected(std::make_error_code(std::errc::not_supported));
        // RLIMIT_CORE is ignored for piped core collectors. Require a host
        // policy for which the zero core-file limit actually applies.
        check = "bootstrap.environment.core_pattern";
        const LinuxImageDescriptor core{
            ::open("/proc/sys/kernel/core_pattern", O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
        if (core.Get() < 0)
            return std::unexpected(LinuxImageError());
        char first = 0;
        if (::read(core.Get(), &first, 1) != 1 || first == '|')
            return std::unexpected(std::make_error_code(std::errc::not_supported));
        return {};
    }

    UE_LINUX_BOOTSTRAP inline long LinuxSetExactLimit(int resource, std::uint64_t value) noexcept
    {
        static_assert(sizeof(rlim_t) == sizeof(std::uint64_t));
        const struct rlimit wanted{value, value};
        auto result = LinuxRaw(SYS_prlimit64, 0, resource, LinuxPointer(&wanted), 0);
        if (result < 0)
            return result;
        struct rlimit observed{};
        result = LinuxRaw(SYS_prlimit64, 0, resource, 0, LinuxPointer(&observed));
        if (result < 0)
            return result;
        return observed.rlim_cur == value && observed.rlim_max == value ? 0 : -EPERM;
    }

    UE_LINUX_BOOTSTRAP inline long LinuxInstallLandlock() noexcept
    {
        // ABI 3 filesystem rights, including REFER and TRUNCATE. No grants.
        // Seccomp separately denies every filesystem and device syscall.
        const std::uint64_t handled = (1ULL << 15) - 1;
        const auto rules =
            LinuxRaw(SYS_landlock_create_ruleset, LinuxPointer(&handled), sizeof(handled), 0);
        if (rules < 0)
            return rules;
        const auto applied = LinuxRaw(SYS_landlock_restrict_self, rules, 0);
        const auto closed = LinuxRaw(SYS_close, rules);
        return applied < 0 ? applied : closed;
    }

    UE_LINUX_BOOTSTRAP inline long LinuxInstallNotificationFilter(bool mediated) noexcept
    {
        // All execveat calls notify, not merely those with a particular fd.
        // Absolute pathnames ignore dirfd. The commit transition continues
        // exactly one trusted bootstrap notification and closes the listener.
        // No arbitrary subject notification may ever be continued.
        constexpr auto denied = SECCOMP_RET_ERRNO | EPERM;
        sock_filter instructions[]{
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, arch)),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS),
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
            // Only read/write on the sole explicitly admitted stream fd.
            // No sendmsg/recvmsg, dup, open, connect or descriptor transfer.
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_read, 1, 0),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_write, 0, 5),
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0])),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 5, 0, 3),
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0]) + 4),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, mediated ? SECCOMP_RET_ALLOW : denied),
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_execveat, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_USER_NOTIF),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_exit, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_exit_group, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_close, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_nanosleep, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_clock_nanosleep, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_sendmsg, 1, 0),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_write, 0, 5),
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0])),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 4, 0, 3),
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0]) + 4),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
            BPF_STMT(BPF_RET | BPF_K, denied)};
        sock_fprog program{static_cast<unsigned short>(sizeof(instructions) / sizeof(sock_filter)),
                           instructions};
        return LinuxRaw(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_NEW_LISTENER,
                        LinuxPointer(&program));
    }

    inline constexpr char LinuxExecPath[] = "";
    inline constexpr char LinuxExecName[] = "ue-subject";
    inline constexpr const char* LinuxExecArguments[]{LinuxExecName, nullptr};
    inline constexpr const char* LinuxExecEnvironment[]{nullptr};
    enum class ELinuxBootstrapCheck : int
    {
        Ready,
        Parent,
        Descriptors,
        Identity,
        Privileges,
        Limits,
        Landlock,
        Seccomp,
        Exec
    };
    struct SLinuxBootstrapNotice
    {
        ELinuxBootstrapCheck Check;
        int Error;
    };

    [[nodiscard]] inline const char* LinuxBootstrapLabel(ELinuxBootstrapCheck check) noexcept
    {
        switch (check)
        {
        case ELinuxBootstrapCheck::Ready:
            return "bootstrap.ready";
        case ELinuxBootstrapCheck::Parent:
            return "bootstrap.parent";
        case ELinuxBootstrapCheck::Descriptors:
            return "bootstrap.descriptors";
        case ELinuxBootstrapCheck::Identity:
            return "bootstrap.identity";
        case ELinuxBootstrapCheck::Privileges:
            return "bootstrap.privileges";
        case ELinuxBootstrapCheck::Limits:
            return "bootstrap.limits";
        case ELinuxBootstrapCheck::Landlock:
            return "bootstrap.landlock";
        case ELinuxBootstrapCheck::Seccomp:
            return "bootstrap.seccomp";
        case ELinuxBootstrapCheck::Exec:
            return "bootstrap.exec";
        }
        return "bootstrap.protocol";
    }

    [[noreturn]] UE_LINUX_BOOTSTRAP inline void
    LinuxBootstrapFail(int control, ELinuxBootstrapCheck check, long error) noexcept
    {
        const SLinuxBootstrapNotice notice{check, static_cast<int>(error < 0 ? -error : EPROTO)};
        (void)LinuxRaw(SYS_write, control, LinuxPointer(&notice), sizeof(notice));
        (void)LinuxRaw(SYS_exit_group, 126);
        __builtin_unreachable();
    }

    [[noreturn]] UE_LINUX_BOOTSTRAP inline void LinuxBootstrap(int image, int control, long parent,
                                                               std::uint64_t addressSpace,
                                                               std::uint32_t cpu,
                                                               int mediation) noexcept
    {
        using enum ELinuxBootstrapCheck;
        auto result = LinuxRaw(SYS_prctl, PR_SET_PDEATHSIG, SIGKILL);
        int death = 0;
        if (result < 0 || LinuxRaw(SYS_getppid) != parent ||
            LinuxRaw(SYS_prctl, PR_GET_PDEATHSIG, LinuxPointer(&death)) != 0 || death != SIGKILL)
            LinuxBootstrapFail(control, Parent, result);
        result = LinuxRaw(SYS_dup3, image, 3, O_CLOEXEC);
        if (result != 3)
            LinuxBootstrapFail(control, Descriptors, result);
        result = LinuxRaw(SYS_dup3, control, 4, O_CLOEXEC);
        if (result != 4)
            LinuxBootstrapFail(control, Descriptors, result);
        control = 4;
        const bool mediated = mediation >= 0;
        if (mediated &&
            (LinuxRaw(SYS_dup3, mediation, 5, 0) != 5 ||
             LinuxRaw(SYS_fcntl, 5, F_GETFD) != 0))
            LinuxBootstrapFail(control, Descriptors, -EPERM);
        if (LinuxRaw(SYS_close_range, 0, 2, 0) != 0 ||
            LinuxRaw(SYS_close_range, mediated ? 6 : 5, UINT_MAX, 0) != 0 ||
            LinuxRaw(SYS_fcntl, 3, F_GETFD) != FD_CLOEXEC ||
            LinuxRaw(SYS_fcntl, 4, F_GETFD) != FD_CLOEXEC)
            LinuxBootstrapFail(control, Descriptors, -EPERM);
        const auto seals = LinuxRaw(SYS_fcntl, 3, F_GET_SEALS);
        if (seals < 0 || (seals & LinuxImageSeals) != LinuxImageSeals)
            LinuxBootstrapFail(control, Descriptors, seals < 0 ? seals : -EPERM);
        result = LinuxUnprivileged();
        if (result < 0)
            LinuxBootstrapFail(control, Identity, result);
        result = LinuxRaw(SYS_prctl, PR_SET_NO_NEW_PRIVS, 1);
        if (result < 0 || LinuxRaw(SYS_prctl, PR_GET_NO_NEW_PRIVS) != 1)
            LinuxBootstrapFail(control, Privileges, result);
        if ((result = LinuxSetExactLimit(RLIMIT_AS, addressSpace)) < 0 ||
            (result = LinuxSetExactLimit(RLIMIT_CPU, cpu)) < 0 ||
            (result = LinuxSetExactLimit(RLIMIT_CORE, 0)) < 0 ||
            (result = LinuxSetExactLimit(RLIMIT_NOFILE, mediated ? 6 : 5)) < 0 ||
            (result = LinuxSetExactLimit(RLIMIT_FSIZE, 0)) < 0)
            LinuxBootstrapFail(control, Limits, result);
        result = LinuxInstallLandlock();
        if (result < 0)
            LinuxBootstrapFail(control, Landlock, result);
        const auto listener = LinuxInstallNotificationFilter(mediated);
        if (listener < 0)
            LinuxBootstrapFail(control, Seccomp, listener);

        SLinuxBootstrapNotice notice{Ready, 0};
        iovec payload{&notice, sizeof(notice)};
        alignas(cmsghdr) unsigned char ancillary[CMSG_SPACE(sizeof(int))]{};
        msghdr message{};
        message.msg_iov = &payload;
        message.msg_iovlen = 1;
        message.msg_control = ancillary;
        message.msg_controllen = sizeof(ancillary);
        auto* rights = reinterpret_cast<cmsghdr*>(ancillary);
        rights->cmsg_level = SOL_SOCKET;
        rights->cmsg_type = SCM_RIGHTS;
        rights->cmsg_len = CMSG_LEN(sizeof(int));
        const int listenerFd = static_cast<int>(listener);
        __builtin_memcpy(CMSG_DATA(rights), &listenerFd, sizeof(listenerFd));
        const auto sent = LinuxRaw(SYS_sendmsg, control, LinuxPointer(&message), MSG_NOSIGNAL);
        if (LinuxRaw(SYS_close, listener) != 0 || sent != static_cast<long>(sizeof(notice)))
            LinuxBootstrapFail(control, Seccomp, sent);

        // Only trusted bootstrap code reaches this syscall. The kernel stops
        // it at USER_NOTIF before the image can execute. The host may continue
        // this exact notification once, after renewed authorization.
        result =
            LinuxRaw(SYS_execveat, 3, LinuxPointer(LinuxExecPath), LinuxPointer(LinuxExecArguments),
                     LinuxPointer(LinuxExecEnvironment), AT_EMPTY_PATH);
        LinuxBootstrapFail(control, Exec, result);
    }

#undef UE_LINUX_BOOTSTRAP

    using LinuxDeadline = std::chrono::steady_clock::time_point;
    inline constexpr auto LinuxPreparationTimeout = std::chrono::seconds{5};

    [[nodiscard]] inline TResult<void> LinuxPoll(int file, int child,
                                                 LinuxDeadline deadline) noexcept
    {
        for (;;)
        {
            const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
                                       deadline - std::chrono::steady_clock::now())
                                       .count();
            if (remaining <= 0)
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            const auto milliseconds = remaining > INT_MAX ? INT_MAX : static_cast<int>(remaining);
            pollfd descriptors[2]{{file, POLLIN, 0}, {child, POLLIN, 0}};
            const auto result = ::poll(descriptors, child >= 0 ? 2 : 1, milliseconds);
            if (result < 0 && errno == EINTR)
                continue;
            if (result < 0)
                return std::unexpected(LinuxImageError());
            if (!result)
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            if (descriptors[0].revents & (POLLERR | POLLNVAL))
                return std::unexpected(std::make_error_code(std::errc::io_error));
            if (descriptors[0].revents & (POLLIN | POLLHUP))
                return {};
            if (child >= 0 && descriptors[1].revents)
                return std::unexpected(std::make_error_code(std::errc::no_such_process));
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }
    }

    struct SLinuxPreparationFailure
    {
        std::error_code Error;
        std::error_code CleanupError{};
        const char* Check = nullptr;
    };

    struct SLinuxChildExit
    {
        int ExitCode = 0;
        int Signal = 0;
        bool Expired = false;
    };

    class LinuxPreparedChild final
    {
    public:
        LinuxPreparedChild(int pid, int pidfd, int control) noexcept
            : Pid_(pid), Pidfd_(pidfd), Control_(control)
        {
        }
        LinuxPreparedChild(const LinuxPreparedChild&) = delete;
        LinuxPreparedChild& operator=(const LinuxPreparedChild&) = delete;
        LinuxPreparedChild(LinuxPreparedChild&&) noexcept = default;
        LinuxPreparedChild& operator=(LinuxPreparedChild&&) = delete;
        ~LinuxPreparedChild()
        {
            if (!Reaped_ && Pidfd_.Get() >= 0)
                (void)LinuxRaw(SYS_pidfd_send_signal, Pidfd_.Get(), SIGKILL, 0, 0);
        }

        [[nodiscard]] int ProcessId() const noexcept
        {
            return Pid_;
        }

        [[nodiscard]] TResult<void> Stop() noexcept
        {
            if (Reaped_)
                return {};
            Listener_.Reset();
            const auto sent = LinuxRaw(SYS_pidfd_send_signal, Pidfd_.Get(), SIGKILL, 0, 0);
            const auto reaped = Reap(std::chrono::steady_clock::now() + LinuxPreparationTimeout);
            if (!reaped)
                return std::unexpected(sent < 0 && sent != -ESRCH ? LinuxRawError(sent)
                                                                  : reaped.error());
            return {};
        }

        [[nodiscard]] TResult<void> Commit(bool& attempted) noexcept
        {
            if (attempted)
                return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
            const auto verified = Verify();
            if (!verified)
                return verified;
            seccomp_notif_resp response{};
            response.id = Notification_.id;
            response.flags = SECCOMP_USER_NOTIF_FLAG_CONTINUE;
            // Do not retry a possibly committed notification. No subject
            // notification is ever received or answered by the host.
            attempted = true;
            const auto result = ::ioctl(Listener_.Get(), SECCOMP_IOCTL_NOTIF_SEND, &response);
            const auto error = result != 0 ? LinuxImageError() : std::error_code{};
            Listener_.Reset();
            if (error)
                return std::unexpected(error);
            return {};
        }

        [[nodiscard]] TResult<SLinuxChildExit> Collect(LinuxDeadline deadline,
                                                       const char*& check) noexcept
        {
            check = "supervision.wait";
            bool expired = false;
            auto reaped = Reap(deadline);
            if (!reaped && reaped.error() == std::errc::timed_out)
            {
                expired = true;
                const auto sent = LinuxRaw(SYS_pidfd_send_signal, Pidfd_.Get(), SIGKILL, 0, 0);
                if (sent < 0 && sent != -ESRCH)
                    return std::unexpected(LinuxRawError(sent));
                reaped = Reap(std::chrono::steady_clock::now() + LinuxPreparationTimeout);
            }
            if (!reaped)
                return std::unexpected(reaped.error());

            check = "supervision.notice";
            SLinuxBootstrapNotice notice{};
            ssize_t received;
            do
            {
                received =
                    ::recv(Control_.Get(), &notice, sizeof(notice), MSG_DONTWAIT | MSG_TRUNC);
            } while (received < 0 && errno == EINTR);
            if (received < 0)
                return std::unexpected(LinuxImageError());
            if (received)
            {
                if (received != static_cast<ssize_t>(sizeof(notice)) ||
                    notice.Check != ELinuxBootstrapCheck::Exec || notice.Error <= 0)
                    return std::unexpected(std::make_error_code(std::errc::protocol_error));
                check = "bootstrap.exec";
                return std::unexpected(std::error_code{notice.Error, std::generic_category()});
            }
            check = "supervision.status";
            if (reaped->si_code == CLD_EXITED)
                return SLinuxChildExit{reaped->si_status, 0, expired};
            if (reaped->si_code == CLD_KILLED)
                return SLinuxChildExit{0, reaped->si_status, expired};
            return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));
        }

        [[nodiscard]] std::unexpected<SLinuxPreparationFailure> Refuse(std::error_code error,
                                                                       const char* check) noexcept
        {
            const auto stopped = Stop();
            return std::unexpected(SLinuxPreparationFailure{
                error, stopped ? std::error_code{} : stopped.error(), check});
        }

        [[nodiscard]] std::expected<void, SLinuxPreparationFailure>
        Receive(LinuxDeadline deadline) noexcept
        {
            const auto readable = LinuxPoll(Control_.Get(), Pidfd_.Get(), deadline);
            if (!readable)
                return Refuse(readable.error(), "bootstrap.notice");
            SLinuxBootstrapNotice notice{};
            iovec payload{&notice, sizeof(notice)};
            alignas(cmsghdr) unsigned char ancillary[CMSG_SPACE(sizeof(int))]{};
            msghdr message{};
            message.msg_iov = &payload;
            message.msg_iovlen = 1;
            message.msg_control = ancillary;
            message.msg_controllen = sizeof(ancillary);
            const auto received =
                ::recvmsg(Control_.Get(), &message, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
            if (received < 0)
                return Refuse(LinuxImageError(), "bootstrap.notice");
            unsigned int count = 0;
            bool valid = !(message.msg_flags & (MSG_TRUNC | MSG_CTRUNC));
            for (auto* header = CMSG_FIRSTHDR(&message); header;
                 header = CMSG_NXTHDR(&message, header))
            {
                if (header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS ||
                    header->cmsg_len < CMSG_LEN(0))
                {
                    valid = false;
                    continue;
                }
                const auto bytes = header->cmsg_len - CMSG_LEN(0);
                if (bytes % sizeof(int))
                    valid = false;
                for (std::size_t offset = 0; offset + sizeof(int) <= bytes; offset += sizeof(int))
                {
                    int descriptor = -1;
                    std::memcpy(&descriptor, CMSG_DATA(header) + offset, sizeof(descriptor));
                    if (++count == 1)
                        Listener_.Reset(descriptor);
                    else
                        (void)::close(descriptor);
                }
            }
            if (received != static_cast<ssize_t>(sizeof(notice)) || !valid)
                return Refuse(std::make_error_code(std::errc::protocol_error), "bootstrap.notice");
            if (notice.Check != ELinuxBootstrapCheck::Ready && notice.Error > 0 && !count)
                return Refuse({notice.Error, std::generic_category()},
                              LinuxBootstrapLabel(notice.Check));
            if (notice.Check != ELinuxBootstrapCheck::Ready || notice.Error || count != 1 ||
                Listener_.Get() < 0 || ::fcntl(Listener_.Get(), F_GETFD) != FD_CLOEXEC)
                return Refuse(std::make_error_code(std::errc::protocol_error),
                              "bootstrap.listener");
            const auto pending = LinuxPoll(Listener_.Get(), Pidfd_.Get(), deadline);
            if (!pending)
                return Refuse(pending.error(), "bootstrap.notification");
            if (::ioctl(Listener_.Get(), SECCOMP_IOCTL_NOTIF_RECV, &Notification_) != 0)
                return Refuse(LinuxImageError(), "bootstrap.notification");
            const auto verified = Verify();
            if (!verified)
                return Refuse(verified.error(), "bootstrap.verify");
            return {};
        }

        [[nodiscard]] TResult<void> Verify() const noexcept
        {
            if (Notification_.pid != static_cast<std::uint32_t>(Pid_) || Notification_.flags ||
                Notification_.data.arch != AUDIT_ARCH_X86_64 ||
                Notification_.data.nr != SYS_execveat || Notification_.data.args[0] != 3 ||
                Notification_.data.args[1] != reinterpret_cast<std::uintptr_t>(LinuxExecPath) ||
                Notification_.data.args[2] !=
                    reinterpret_cast<std::uintptr_t>(LinuxExecArguments) ||
                Notification_.data.args[3] !=
                    reinterpret_cast<std::uintptr_t>(LinuxExecEnvironment) ||
                Notification_.data.args[4] != AT_EMPTY_PATH || Notification_.data.args[5])
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            auto id = Notification_.id;
            if (::ioctl(Listener_.Get(), SECCOMP_IOCTL_NOTIF_ID_VALID, &id) != 0)
                return std::unexpected(LinuxImageError());
            const auto alive = LinuxRaw(SYS_pidfd_send_signal, Pidfd_.Get(), 0, 0, 0);
            if (alive < 0)
                return std::unexpected(LinuxRawError(alive));
            return {};
        }

    private:
        [[nodiscard]] TResult<siginfo_t> Reap(LinuxDeadline deadline) noexcept
        {
            if (Reaped_)
                return std::unexpected(std::make_error_code(std::errc::no_child_process));
            const auto ready = LinuxPoll(Pidfd_.Get(), -1, deadline);
            if (!ready)
                return std::unexpected(ready.error());
            siginfo_t information{};
            int result;
            do
            {
                result = ::waitid(P_PIDFD, static_cast<id_t>(Pidfd_.Get()), &information,
                                  WEXITED | WNOHANG);
            } while (result < 0 && errno == EINTR);
            if (result < 0)
                return std::unexpected(LinuxImageError());
            if (information.si_pid != Pid_)
                return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));
            Reaped_ = true;
            return information;
        }

        int Pid_;
        LinuxImageDescriptor Pidfd_;
        LinuxImageDescriptor Control_;
        LinuxImageDescriptor Listener_;
        seccomp_notif Notification_{};
        bool Reaped_ = false;
    };

    [[nodiscard]] inline std::expected<LinuxPreparedChild, SLinuxPreparationFailure>
    PrepareLinuxChild(int image, std::uint64_t addressSpace, std::uint32_t cpu,
                      int mediation = -1) noexcept
    {
        const char* check = nullptr;
        const auto environment = CheckLinuxPreparationEnvironment(check);
        if (!environment)
            return std::unexpected(SLinuxPreparationFailure{environment.error(), {}, check});
        int pair[2]{};
        if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair) != 0)
            return std::unexpected(
                SLinuxPreparationFailure{LinuxImageError(), {}, "bootstrap.channel"});
        LinuxImageDescriptor host{pair[0]};
        LinuxImageDescriptor child{pair[1]};
        const int minimum = mediation >= 0 ? 6 : 5;
        LinuxImageDescriptor imageCopy{::fcntl(image, F_DUPFD_CLOEXEC, minimum)};
        if (imageCopy.Get() < 0)
            return std::unexpected(
                SLinuxPreparationFailure{LinuxImageError(), {}, "bootstrap.image"});
        LinuxImageDescriptor childCopy{::fcntl(child.Get(), F_DUPFD_CLOEXEC, minimum)};
        if (childCopy.Get() < 0)
            return std::unexpected(
                SLinuxPreparationFailure{LinuxImageError(), {}, "bootstrap.channel"});
        LinuxImageDescriptor mediationCopy{
            mediation >= 0 ? ::fcntl(mediation, F_DUPFD_CLOEXEC, minimum) : -1};
        if (mediation >= 0 && mediationCopy.Get() < 0)
            return std::unexpected(
                SLinuxPreparationFailure{LinuxImageError(), {}, "bootstrap.mediation"});
        const std::uint64_t blocked = UINT64_MAX;
        std::uint64_t previous = 0;
        const auto mask = LinuxRaw(SYS_rt_sigprocmask, SIG_SETMASK, LinuxPointer(&blocked),
                                   LinuxPointer(&previous), sizeof(blocked));
        if (mask < 0)
            return std::unexpected(
                SLinuxPreparationFailure{LinuxRawError(mask), {}, "bootstrap.signal_mask"});
        int pidfd = -1;
        clone_args arguments{};
        arguments.flags = CLONE_PIDFD | CLONE_CLEAR_SIGHAND;
        arguments.pidfd = reinterpret_cast<std::uintptr_t>(&pidfd);
        arguments.exit_signal = SIGCHLD;
        const auto parent = LinuxRaw(SYS_getpid);
        const auto imageFd = imageCopy.Get();
        const auto controlFd = childCopy.Get();
        const auto mediationFd = mediationCopy.Get();
        const auto cloned = LinuxRaw(SYS_clone3, LinuxPointer(&arguments), sizeof(arguments));
        if (!cloned)
            LinuxBootstrap(imageFd, controlFd, parent, addressSpace, cpu, mediationFd);
        const auto restored =
            LinuxRaw(SYS_rt_sigprocmask, SIG_SETMASK, LinuxPointer(&previous), 0, sizeof(previous));
        child.Reset();
        childCopy.Reset();
        imageCopy.Reset();
        mediationCopy.Reset();
        if (cloned < 0)
            return std::unexpected(SLinuxPreparationFailure{
                LinuxRawError(cloned), restored < 0 ? LinuxRawError(restored) : std::error_code{},
                "bootstrap.clone"});
        if (pidfd < 0)
            return std::unexpected(SLinuxPreparationFailure{
                std::make_error_code(std::errc::state_not_recoverable),
                std::make_error_code(std::errc::state_not_recoverable), "bootstrap.pidfd"});
        LinuxPreparedChild prepared{static_cast<int>(cloned), pidfd, host.Release()};
        if (restored < 0)
            return prepared.Refuse(LinuxRawError(restored), "bootstrap.signal_mask");
        const auto received =
            prepared.Receive(std::chrono::steady_clock::now() + LinuxPreparationTimeout);
        if (!received)
            return std::unexpected(received.error());
        return prepared;
    }
} // namespace ue::isolation::detail
#endif
