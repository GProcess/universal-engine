#pragma once

#include "LinuxToolCgroup.hpp"
#include "ToolAdmission.hpp"

#if defined(__linux__)
#include <climits>
#include <csignal>
#include <linux/close_range.h>
#include <linux/sched.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>

namespace ue::development::detail
{
    namespace linux_tool
    {
        using linux_cgroup::NativeError;

        // Linux close releases the descriptor even on EINTR; never retry a
        // close using a possibly recycled number. Keep all private fds above 2.
        class Descriptor final
        {
        public:
            Descriptor() = default;
            Descriptor(const Descriptor&) = delete;
            Descriptor& operator=(const Descriptor&) = delete;
            ~Descriptor()
            {
                Reset();
            }
            [[nodiscard]] int Get() const noexcept
            {
                return Value_;
            }
            [[nodiscard]] bool Valid() const noexcept
            {
                return Value_ >= 0;
            }
            void Adopt(int value) noexcept
            {
                Reset();
                Value_ = value;
            }
            void Reset() noexcept
            {
                const int old = std::exchange(Value_, -1);
                if (old >= 0)
                    (void)::close(old);
            }
            [[nodiscard]] TResult<void> AboveStdio() noexcept
            {
                if (!Valid())
                    return std::unexpected(std::make_error_code(std::errc::bad_file_descriptor));
                if (Value_ >= 3)
                    return {};
                const int replacement = ::fcntl(Value_, F_DUPFD_CLOEXEC, 3);
                if (replacement < 0)
                    return std::unexpected(NativeError());
                Adopt(replacement);
                return {};
            }

        private:
            int Value_ = -1;
        };

        [[nodiscard]] inline TResult<void> Pipe(Descriptor& reader, Descriptor& writer,
                                                bool nonblockingReader) noexcept
        {
            int ends[2]{};
            if (::pipe2(ends, O_CLOEXEC) != 0)
                return std::unexpected(NativeError());
            reader.Adopt(ends[0]);
            writer.Adopt(ends[1]);
            const auto readMoved = reader.AboveStdio();
            if (!readMoved)
                return std::unexpected(readMoved.error());
            const auto writeMoved = writer.AboveStdio();
            if (!writeMoved)
                return std::unexpected(writeMoved.error());
            if (nonblockingReader)
            {
                const int flags = ::fcntl(reader.Get(), F_GETFL);
                if (flags < 0 || ::fcntl(reader.Get(), F_SETFL, flags | O_NONBLOCK) != 0)
                    return std::unexpected(NativeError());
            }
            return {};
        }

        // Own immutable strings before publishing their addresses to execve.
        // No PATH lookup, shell, ambient envp or implicit argument rewriting.
        class Invocation final
        {
        public:
            explicit Invocation(const SToolRequest& request)
                : Executable_(request.Tool.Executable.native()),
                  Directory_(request.WorkingDirectory.native())
            {
                Arguments_.reserve(request.Arguments.size() + 1);
                Arguments_.push_back(Executable_);
                Arguments_.insert(Arguments_.end(), request.Arguments.begin(),
                                  request.Arguments.end());
                Environment_.reserve(request.Environment.size());
                for (const auto& entry : request.Environment)
                    Environment_.push_back(entry.Name + "=" + entry.Value);
                for (auto& argument : Arguments_)
                    Argv_.push_back(argument.data());
                Argv_.push_back(nullptr);
                for (auto& entry : Environment_)
                    Envp_.push_back(entry.data());
                Envp_.push_back(nullptr);
            }
            Invocation(const Invocation&) = delete;
            Invocation& operator=(const Invocation&) = delete;
            [[nodiscard]] const char* Executable() const noexcept
            {
                return Executable_.c_str();
            }
            [[nodiscard]] const char* Directory() const noexcept
            {
                return Directory_.c_str();
            }
            [[nodiscard]] char* const* Argv() const noexcept
            {
                return Argv_.data();
            }
            [[nodiscard]] char* const* Envp() const noexcept
            {
                return Envp_.data();
            }

        private:
            std::string Executable_;
            std::string Directory_;
            std::vector<std::string> Arguments_;
            std::vector<std::string> Environment_;
            std::vector<char*> Argv_;
            std::vector<char*> Envp_;
        };

        struct SChildPlan
        {
            const char* Executable;
            const char* Directory;
            char* const* Argv;
            char* const* Envp;
            int Input;
            int Output;
            int Error;
            int Gate;
            int ParentGate;
            int Status;
        };

        // Child side: only prebuilt values and async-signal-safe native calls.
        // Report errno, never diagnostic text or request values. No fallback.
        [[noreturn]] inline void ChildFailure(int status, int error) noexcept
        {
            ssize_t written;
            do
                written = ::write(status, &error, sizeof(error));
            while (written < 0 && errno == EINTR);
            ::_exit(127);
        }

        [[noreturn]] inline void RunChild(const SChildPlan& plan) noexcept
        {
            (void)::close(plan.ParentGate);
            char start = 0;
            ssize_t received;
            do
                received = ::read(plan.Gate, &start, 1);
            while (received < 0 && errno == EINTR);
            if (received != 1 || start != '1')
                ::_exit(126);
            (void)::close(plan.Gate);
#if defined(SYS_close_range)
            if (::syscall(SYS_close_range, 3U, UINT_MAX, CLOSE_RANGE_CLOEXEC) != 0)
                ChildFailure(plan.Status, errno);
#else
            ChildFailure(plan.Status, ENOSYS);
#endif
            if (::dup2(plan.Input, STDIN_FILENO) < 0 || ::dup2(plan.Output, STDOUT_FILENO) < 0 ||
                ::dup2(plan.Error, STDERR_FILENO) < 0 || ::chdir(plan.Directory) != 0)
                ChildFailure(plan.Status, errno);
            // No host handler may run in the child. Signals were blocked before
            // clone; reset dispositions (including ignored signals) before exec.
            struct sigaction action{};
            action.sa_handler = SIG_DFL;
            if (::sigemptyset(&action.sa_mask) != 0)
                ChildFailure(plan.Status, errno);
            for (int signal = 1; signal < NSIG; ++signal)
            {
                if (signal == SIGKILL || signal == SIGSTOP)
                    continue;
                if (::sigaction(signal, &action, nullptr) != 0 && errno != EINVAL)
                    ChildFailure(plan.Status, errno);
            }
            if (::sigprocmask(SIG_SETMASK, &action.sa_mask, nullptr) != 0)
                ChildFailure(plan.Status, errno);
            ::execve(plan.Executable, plan.Argv, plan.Envp);
            ChildFailure(plan.Status, errno);
        }

        // Single-use native process owner, always allocated in a host recovery
        // state before Create. No late assignment, fork fallback or PID search.
        class Child final
        {
        public:
            Child() = default;
            Child(const Child&) = delete;
            Child& operator=(const Child&) = delete;

            [[nodiscard]] TResult<void> Prepare() noexcept
            {
                if (Prepared_)
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_permitted));
                Prepared_ = true;
                Descriptor inputWriter;
                auto result = Pipe(Input_, inputWriter, false);
                if (!result)
                    return result;
                inputWriter.Reset();
                result = Pipe(Stdout, Output_, true);
                if (!result)
                    return result;
                result = Pipe(Stderr, Error_, true);
                if (!result)
                    return result;
                result = Pipe(Status, StatusWriter_, true);
                if (!result)
                    return result;
                int ends[2]{};
                if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends) != 0)
                    return std::unexpected(NativeError());
                Gate_.Adopt(ends[0]);
                ParentGate_.Adopt(ends[1]);
                result = Gate_.AboveStdio();
                if (!result)
                    return result;
                result = ParentGate_.AboveStdio();
                if (!result)
                    return result;
                Ready_ = true;
                return {};
            }

            // Successful native creation is recorded even if later validation
            // or release of the child gate fails. Caller must retain ownership.
            // Host guarantees exclusive child collection and signal policy.
            [[nodiscard]] TResult<void> Create(LinuxToolCgroup& group, const Invocation& inputs,
                                               execution::Deadline deadline,
                                               SLinuxCgroupPolicy policy) noexcept
            {
                if (!Ready_ || Created() || group.CreationFd() < 0)
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                Ready_ = false;
                const auto groupReady = group.VerifyEmpty(policy);
                if (!groupReady)
                    return std::unexpected(groupReady.error());
                if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
                    return std::unexpected(std::make_error_code(std::errc::timed_out));
#if defined(SYS_clone3) && defined(CLONE_INTO_CGROUP) && defined(CLONE_PIDFD) &&                   \
    defined(CLONE_CLEAR_SIGHAND)
                struct sigaction previous{};
                if (::sigaction(SIGCHLD, nullptr, &previous) != 0)
                    return std::unexpected(NativeError());
                if (previous.sa_handler == SIG_IGN || (previous.sa_flags & SA_NOCLDWAIT) != 0)
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                sigset_t blocked{};
                sigset_t oldMask{};
                if (::sigfillset(&blocked) != 0 ||
                    ::sigprocmask(SIG_SETMASK, &blocked, &oldMask) != 0)
                    return std::unexpected(NativeError());
                const SChildPlan plan{inputs.Executable(), inputs.Directory(), inputs.Argv(),
                                      inputs.Envp(),       Input_.Get(),       Output_.Get(),
                                      Error_.Get(),        Gate_.Get(),        ParentGate_.Get(),
                                      StatusWriter_.Get()};
                int pidfd = -1;
                struct clone_args args{};
                args.flags = CLONE_INTO_CGROUP | CLONE_PIDFD | CLONE_CLEAR_SIGHAND;
                args.pidfd = reinterpret_cast<std::uintptr_t>(&pidfd);
                args.exit_signal = SIGCHLD;
                args.cgroup = static_cast<decltype(args.cgroup)>(group.CreationFd());
                const long result = ::syscall(SYS_clone3, &args, sizeof(args));
                if (result == 0)
                    RunChild(plan);
                const auto cloneError = result < 0 ? NativeError() : std::error_code{};
                if (result > 0)
                {
                    Pid_ = static_cast<pid_t>(result);
                    Pidfd_.Adopt(pidfd);
                    group.MarkCreated();
                }
                const auto restore = ::sigprocmask(SIG_SETMASK, &oldMask, nullptr);
                const auto maskError = restore != 0 ? NativeError() : std::error_code{};
                CloseChildEnds();
                if (cloneError)
                    return std::unexpected(cloneError);
                if (maskError)
                {
                    ParentGate_.Reset();
                    return std::unexpected(maskError);
                }
                if (!Pidfd_.Valid())
                {
                    ParentGate_.Reset();
                    return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));
                }
                const auto verified = group.VerifyInitialProcess(static_cast<std::uint32_t>(Pid_));
                if (!verified || execution::IsExpired(deadline, execution::MonotonicClock::now()))
                {
                    ParentGate_.Reset();
                    return std::unexpected(verified ? std::make_error_code(std::errc::timed_out)
                                                    : verified.error());
                }
                MayHaveRun_ = true;
                const auto sent = ::send(ParentGate_.Get(), "1", 1, MSG_NOSIGNAL);
                const auto error =
                    sent < 0 ? NativeError() : std::make_error_code(std::errc::io_error);
                ParentGate_.Reset();
                if (sent != 1)
                    return std::unexpected(error);
                return {};
#else
                (void)group;
                (void)inputs;
                (void)deadline;
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
#endif
            }

            [[nodiscard]] bool Created() const noexcept
            {
                return Pid_ > 0;
            }
            [[nodiscard]] bool MayHaveRun() const noexcept
            {
                return MayHaveRun_;
            }
            [[nodiscard]] bool Reaped() const noexcept
            {
                return Reaped_;
            }
            [[nodiscard]] std::optional<int> ExitCode() const noexcept
            {
                return Exit_;
            }
            [[nodiscard]] std::optional<int> Signal() const noexcept
            {
                return Signal_;
            }

            // Wait only on the owned pidfd. The numeric PID is used solely to
            // reap a creation failure without a pidfd, under exclusive collection.
            [[nodiscard]] TResult<void> Observe() noexcept
            {
                if (!Created() || Reaped_)
                    return {};
                siginfo_t info{};
                const auto type = Pidfd_.Valid() ? P_PIDFD : P_PID;
                const auto id = static_cast<id_t>(Pidfd_.Valid() ? Pidfd_.Get() : Pid_);
                if (::waitid(type, id, &info, WEXITED | WNOHANG) != 0)
                {
                    if (errno == EINTR)
                        return {};
                    return std::unexpected(NativeError());
                }
                if (info.si_pid == 0)
                    return {};
                Reaped_ = true;
                if (info.si_code == CLD_EXITED)
                    Exit_ = info.si_status;
                else if (info.si_code == CLD_KILLED || info.si_code == CLD_DUMPED)
                    Signal_ = info.si_status;
                else
                    return std::unexpected(std::make_error_code(std::errc::state_not_recoverable));
                return {};
            }

            Descriptor Stdout;
            Descriptor Stderr;
            Descriptor Status;

        private:
            void CloseChildEnds() noexcept
            {
                Input_.Reset();
                Output_.Reset();
                Error_.Reset();
                Gate_.Reset();
                StatusWriter_.Reset();
            }

            Descriptor Input_;
            Descriptor Output_;
            Descriptor Error_;
            Descriptor Gate_;
            Descriptor ParentGate_;
            Descriptor StatusWriter_;
            Descriptor Pidfd_;
            pid_t Pid_ = -1;
            std::optional<int> Exit_;
            std::optional<int> Signal_;
            bool Prepared_ = false;
            bool Ready_ = false;
            bool MayHaveRun_ = false;
            bool Reaped_ = false;
        };
    } // namespace linux_tool
} // namespace ue::development::detail
#endif
