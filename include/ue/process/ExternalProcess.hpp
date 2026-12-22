#pragma once

#include <ue/boundary/LocalEndpoint.hpp>
#include <ue/execution/Temporal.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <features.h>
#include <poll.h>
#include <spawn.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__GLIBC__) && defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
#if __GLIBC_PREREQ(2, 34)
#define UE_DETAIL_PROCESS_LINUX 1
#endif
#endif
#endif

namespace ue::process
{
    struct SProcessEnvironmentEntry
    {
        std::string Name;
        std::string Value;
    };

    // Owned, UTF-8 argument/environment values; native absolute paths.
    // No implicit PATH lookup, shell, environment or standard stream inheritance.
    struct SProcessSpecification
    {
        std::filesystem::path Executable;
        std::filesystem::path WorkingDirectory;
        std::vector<std::string> Arguments;
        std::vector<SProcessEnvironmentEntry> Environment;
    };

    enum class EProcessAdmissionPhase
    {
        Preparation,
        Launch,
        Abandonment,
        Termination,
        EndpointTransfer
    };

    using ProcessAdmission = bool (*)(const SProcessSpecification&, EProcessAdmissionPhase,
                                      void*) noexcept;

    struct SProcessPolicy
    {
        ProcessAdmission Trust = nullptr;
        ProcessAdmission Environment = nullptr;
        ProcessAdmission Authorize = nullptr;
        void* Context = nullptr;
    };

    // Separate additive policy: the ordinary process policy and launch
    // path remain unchanged. The callback sees the exact borrowed endpoint.
    using EndpointTransferAuthorization = bool (*)(const SProcessSpecification&,
                                                   const boundary::LocalEndpoint&, void*) noexcept;

    struct SEndpointTransferPolicy
    {
        EndpointTransferAuthorization Authorize = nullptr;
        void* Context = nullptr;
    };

    enum class EProcessExitKind
    {
        NativeExitCode,
        Signal
    };

    struct SProcessExit
    {
        EProcessExitKind Kind;
        std::uint32_t Value;
        bool operator==(const SProcessExit&) const = default;
    };

    enum class EProcessLaunchPhase
    {
        Admission,
        NativePreparation,
        Creation,
        Identity
    };

    struct SProcessLaunchFailure
    {
        EProcessLaunchPhase Phase;
        std::error_code Error;
        bool NativeCodeMayHaveRun = false;
        std::error_code CleanupError{};
    };

    namespace detail
    {
        inline constexpr std::size_t MaxEntries = 128;
        inline constexpr std::size_t MaxTextBytes = 16384;

        inline std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }

        inline std::error_code Denied() noexcept
        {
            return std::make_error_code(std::errc::permission_denied);
        }

        inline std::error_code Unsupported() noexcept
        {
            return std::make_error_code(std::errc::operation_not_supported);
        }

        inline bool ValidUtf8(std::string_view text) noexcept
        {
            for (std::size_t i = 0; i < text.size();)
            {
                const auto lead = static_cast<unsigned char>(text[i++]);
                if (lead == 0)
                    return false;
                if (lead < 0x80)
                    continue;
                unsigned count = 0;
                std::uint32_t value = 0;
                std::uint32_t minimum = 0;
                if (lead >= 0xc2 && lead <= 0xdf)
                {
                    count = 1;
                    value = lead & 0x1fU;
                    minimum = 0x80;
                }
                else if (lead >= 0xe0 && lead <= 0xef)
                {
                    count = 2;
                    value = lead & 0x0fU;
                    minimum = 0x800;
                }
                else if (lead >= 0xf0 && lead <= 0xf4)
                {
                    count = 3;
                    value = lead & 0x07U;
                    minimum = 0x10000;
                }
                else
                    return false;
                if (count > text.size() - i)
                    return false;
                for (unsigned j = 0; j < count; ++j)
                {
                    const auto byte = static_cast<unsigned char>(text[i++]);
                    if ((byte & 0xc0U) != 0x80U)
                        return false;
                    value = (value << 6U) | (byte & 0x3fU);
                }
                if (value < minimum || value > 0x10ffffU || (value >= 0xd800U && value <= 0xdfffU))
                    return false;
            }
            return true;
        }

        inline char Fold(char c) noexcept
        {
            return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        }

        inline bool NameLess(std::string_view a, std::string_view b) noexcept
        {
            return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                                [](char x, char y) { return Fold(x) < Fold(y); });
        }

        inline bool ValidName(std::string_view name) noexcept
        {
            if (name.empty())
                return false;
            for (std::size_t i = 0; i < name.size(); ++i)
            {
                const char c = Fold(name[i]);
                if (!(c >= 'A' && c <= 'Z') && c != '_' && !(i != 0 && c >= '0' && c <= '9'))
                    return false;
            }
            return true;
        }

        inline bool AbsolutePath(const std::filesystem::path& path)
        {
            if (!path.is_absolute())
                return false;
#if defined(_WIN32)
            const auto& text = path.native();
            // The initial profile accepts local drive paths, not device or UNC paths.
            return text.size() >= 3 && text[1] == L':' &&
                   ((text[0] >= L'A' && text[0] <= L'Z') || (text[0] >= L'a' && text[0] <= L'z')) &&
                   text.find(L':', 2) == std::wstring::npos &&
                   text.find(L'"') == std::wstring::npos;
#else
            return true;
#endif
        }

        inline TResult<void> Validate(const SProcessSpecification& spec)
        {
            if (!AbsolutePath(spec.Executable) || !AbsolutePath(spec.WorkingDirectory) ||
                spec.Arguments.size() > MaxEntries || spec.Environment.size() > MaxEntries)
                return std::unexpected(Invalid());
            std::size_t remaining = MaxTextBytes;
            const auto accept = [&remaining](std::string_view text)
            {
                if (text.size() >= remaining || !ValidUtf8(text))
                    return false;
                remaining -= text.size() + 1;
                return true;
            };
            for (const auto* path : {&spec.Executable, &spec.WorkingDirectory})
            {
                if (path->native().size() >= remaining)
                    return std::unexpected(Invalid());
                const auto bytes = path->u8string();
                if (!accept({reinterpret_cast<const char*>(bytes.data()), bytes.size()}))
                    return std::unexpected(Invalid());
            }
            for (const auto& arg : spec.Arguments)
                if (!accept(arg))
                    return std::unexpected(Invalid());
            for (std::size_t i = 0; i < spec.Environment.size(); ++i)
            {
                const auto& entry = spec.Environment[i];
                if (!accept(entry.Name) || !ValidName(entry.Name) || !accept(entry.Value))
                    return std::unexpected(Invalid());
                for (std::size_t j = 0; j < i; ++j)
                    if (!NameLess(entry.Name, spec.Environment[j].Name) &&
                        !NameLess(spec.Environment[j].Name, entry.Name))
                        return std::unexpected(Invalid());
            }
            std::error_code error;
            if (!std::filesystem::is_regular_file(spec.Executable, error))
                return std::unexpected(
                    error ? error : std::make_error_code(std::errc::no_such_file_or_directory));
            if (!std::filesystem::is_directory(spec.WorkingDirectory, error))
                return std::unexpected(error ? error
                                             : std::make_error_code(std::errc::not_a_directory));
            return {};
        }

        inline bool Admitted(const SProcessSpecification& spec, const SProcessPolicy& policy,
                             EProcessAdmissionPhase phase) noexcept
        {
            return policy.Trust && policy.Environment && policy.Authorize &&
                   policy.Trust(spec, phase, policy.Context) &&
                   policy.Environment(spec, phase, policy.Context) &&
                   policy.Authorize(spec, phase, policy.Context);
        }

        // Bound each native wait to a representable interval; recompute after
        // interruption or a capped wait. Readiness is checked before expiry.
        inline int WaitMilliseconds(execution::OptionalDeadline deadline) noexcept
        {
            if (!deadline)
                return -1;
            const auto now = execution::MonotonicClock::now();
            if (*deadline <= now)
                return 0;
            constexpr auto cap = std::chrono::milliseconds{2147483647};
            const auto duration = std::chrono::duration_cast<execution::MonotonicDuration>(cap);
            if (now <= execution::Deadline::max() - duration && *deadline > now + duration)
                return static_cast<int>(cap.count());
            return static_cast<int>(
                std::chrono::ceil<std::chrono::milliseconds>(*deadline - now).count());
        }

#if defined(_WIN32)
        inline std::error_code NativeError() noexcept
        {
            return {static_cast<int>(::GetLastError()), std::system_category()};
        }

        class Handle final
        {
        public:
            explicit Handle(HANDLE value = nullptr) noexcept : Value(value)
            {
            }
            Handle(const Handle&) = delete;
            Handle& operator=(const Handle&) = delete;
            ~Handle()
            {
                if (Value && Value != INVALID_HANDLE_VALUE)
                    ::CloseHandle(Value);
            }
            HANDLE Value;
        };

        inline std::wstring Wide(std::string_view value)
        {
            if (value.empty())
                return {};
            const int size = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                                   static_cast<int>(value.size()), nullptr, 0);
            if (!size)
                throw std::system_error(NativeError());
            std::wstring result(static_cast<std::size_t>(size), L'\0');
            if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                      static_cast<int>(value.size()), result.data(), size) != size)
                throw std::system_error(NativeError());
            return result;
        }

        // Microsoft CRT argv quoting. argv[0] is the explicit executable
        // path (the restricted path profile forbids embedded quotation marks).
        inline void AppendArgument(std::wstring& command, std::wstring_view argument)
        {
            command += L" \"";
            std::size_t slashes = 0;
            for (wchar_t c : argument)
            {
                if (c == L'\\')
                {
                    ++slashes;
                    continue;
                }
                command.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
                slashes = 0;
                command += c;
            }
            command.append(2 * slashes, L'\\');
            command += L'"';
        }
#elif defined(UE_DETAIL_PROCESS_LINUX)
        inline std::error_code NativeError(int error = errno) noexcept
        {
            return {error, std::generic_category()};
        }

        inline int OpenPidfd(pid_t pid) noexcept
        {
            return static_cast<int>(::syscall(SYS_pidfd_open, pid, 0U));
        }

        inline int SignalPidfd(int fd, int signal) noexcept
        {
            return static_cast<int>(::syscall(SYS_pidfd_send_signal, fd, signal, nullptr, 0U));
        }

        inline TResult<void> CheckLinuxHost() noexcept
        {
            struct sigaction action{};
            if (::sigaction(SIGCHLD, nullptr, &action) != 0)
                return std::unexpected(NativeError());
            if (action.sa_handler == SIG_IGN || (action.sa_flags & SA_NOCLDWAIT) != 0)
                return std::unexpected(Unsupported());
            const int fd = OpenPidfd(::getpid());
            if (fd < 0)
                return std::unexpected(NativeError());
            const int signalResult = SignalPidfd(fd, 0);
            const auto signalError = signalResult == 0 ? std::error_code{} : NativeError();
            siginfo_t info{};
            const int waitResult =
                ::waitid(P_PIDFD, static_cast<id_t>(fd), &info, WEXITED | WNOHANG);
            const int waitError = errno;
            ::close(fd);
            if (signalError)
                return std::unexpected(signalError);
            if (waitResult != -1 || waitError != ECHILD)
                return std::unexpected(Unsupported());
            return {};
        }

        // Only used when creation succeeded but pidfd acquisition failed.
        // Exclusive child collection is an indispensable host precondition:
        // the unreaped child PID cannot be reused under that precondition.
        inline std::error_code CollectWithoutPidfd(pid_t pid) noexcept
        {
            int status = 0;
            pid_t result;
            do
                result = ::waitpid(pid, &status, WNOHANG);
            while (result == -1 && errno == EINTR);
            if (result == pid)
                return {};
            if (result == -1)
                return NativeError();
            const int sent = ::kill(pid, SIGKILL);
            const auto signalError =
                sent == 0 || errno == ESRCH ? std::error_code{} : NativeError();
            do
                result = ::waitpid(pid, &status, 0);
            while (result == -1 && errno == EINTR);
            if (result != pid)
                return NativeError();
            return signalError;
        }
#endif

        // Internal native owner. The host serializes operations and maintains
        // the approved environment for the entire child lifetime.
        class NativeChild final
        {
        public:
            NativeChild() = default;
            NativeChild(const NativeChild&) = delete;
            NativeChild& operator=(const NativeChild&) = delete;
            NativeChild& operator=(NativeChild&&) = delete;
            NativeChild(NativeChild&& other) noexcept
                : Id_(std::exchange(other.Id_, 0)), Exit_(other.Exit_)
#if defined(_WIN32)
                  ,
                  Handle_(std::exchange(other.Handle_, nullptr))
#elif defined(UE_DETAIL_PROCESS_LINUX)
                  ,
                  Fd_(std::exchange(other.Fd_, -1))
#endif
            {
            }
            ~NativeChild()
            {
                if (Id_ != 0)
                {
                    (void)Cleanup();
                    Close();
                }
            }

            std::uint64_t Id() const noexcept
            {
                return Id_;
            }

            static std::expected<NativeChild, SProcessLaunchFailure>
            Start(const SProcessSpecification& spec,
                  const boundary::LocalEndpoint* endpoint = nullptr)
            {
                using enum EProcessLaunchPhase;
#if defined(_WIN32)
                Handle transferred;
                if (endpoint && !::DuplicateHandle(::GetCurrentProcess(), endpoint->Native(),
                                                   ::GetCurrentProcess(), &transferred.Value, 0,
                                                   TRUE, DUPLICATE_SAME_ACCESS))
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                std::wstring command = L"\"" + spec.Executable.native() + L"\"";
                for (const auto& arg : spec.Arguments)
                    AppendArgument(command, Wide(arg));
                if (endpoint)
                    AppendArgument(command, std::to_wstring(reinterpret_cast<std::uintptr_t>(
                                                transferred.Value)));
                if (command.size() >= 32767)
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, Invalid()});
                std::vector<const SProcessEnvironmentEntry*> entries;
                for (const auto& entry : spec.Environment)
                    entries.push_back(&entry);
                std::sort(entries.begin(), entries.end(),
                          [](const auto* a, const auto* b) { return NameLess(a->Name, b->Name); });
                std::wstring environment;
                for (const auto* entry : entries)
                {
                    environment += Wide(entry->Name);
                    environment += L'=';
                    environment += Wide(entry->Value);
                    environment += L'\0';
                }
                if (environment.empty())
                    environment += L'\0';
                environment += L'\0';
                SECURITY_ATTRIBUTES security{static_cast<DWORD>(sizeof(SECURITY_ATTRIBUTES)),
                                             nullptr, TRUE};
                const Handle nullHandle{::CreateFileW(
                    L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
                if (nullHandle.Value == INVALID_HANDLE_VALUE)
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                SIZE_T size = 0;
                (void)::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
                if (size == 0)
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) /
                                                      sizeof(std::max_align_t));
                auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
                if (!::InitializeProcThreadAttributeList(list, 1, 0, &size))
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                struct SList
                {
                    LPPROC_THREAD_ATTRIBUTE_LIST Value;
                    ~SList()
                    {
                        ::DeleteProcThreadAttributeList(Value);
                    }
                } listOwner{list};
                std::array<HANDLE, 2> inherited{nullHandle.Value, transferred.Value};
                const SIZE_T inheritedSize = sizeof(HANDLE) * (endpoint ? 2U : 1U);
                if (!::UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                 inherited.data(), inheritedSize, nullptr, nullptr))
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                STARTUPINFOEXW startup{};
                startup.StartupInfo.cb = static_cast<DWORD>(sizeof(startup));
                startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
                startup.StartupInfo.hStdInput = nullHandle.Value;
                startup.StartupInfo.hStdOutput = nullHandle.Value;
                startup.StartupInfo.hStdError = nullHandle.Value;
                startup.lpAttributeList = list;
                PROCESS_INFORMATION information{};
                if (!::CreateProcessW(spec.Executable.c_str(), command.data(), nullptr, nullptr,
                                      TRUE,
                                      EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT |
                                          CREATE_NO_WINDOW,
                                      environment.data(), spec.WorkingDirectory.c_str(),
                                      &startup.StartupInfo, &information))
                    return std::unexpected(SProcessLaunchFailure{Creation, NativeError()});
                const Handle thread{information.hThread};
                NativeChild child;
                child.Id_ = information.dwProcessId;
                child.Handle_ = information.hProcess;
                return child;
#elif defined(UE_DETAIL_PROCESS_LINUX)
                const auto host = CheckLinuxHost();
                if (!host)
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, host.error()});
                const boundary::detail::EndpointOwner transferred{
                    endpoint ? ::fcntl(endpoint->Native(), F_DUPFD_CLOEXEC, 4) : -1};
                if (endpoint && transferred.Value < 0)
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                std::array<char, 2> endpointArgument{'3', '\0'};
                std::vector<char*> arguments;
                arguments.reserve(spec.Arguments.size() + (endpoint ? 3U : 2U));
                arguments.push_back(const_cast<char*>(spec.Executable.c_str()));
                for (const auto& arg : spec.Arguments)
                    arguments.push_back(const_cast<char*>(arg.c_str()));
                if (endpoint)
                    arguments.push_back(endpointArgument.data());
                arguments.push_back(nullptr);
                std::vector<std::string> variables;
                variables.reserve(spec.Environment.size());
                for (const auto& entry : spec.Environment)
                    variables.push_back(entry.Name + "=" + entry.Value);
                std::vector<char*> environment;
                environment.reserve(variables.size() + 1);
                for (auto& variable : variables)
                    environment.push_back(variable.data());
                environment.push_back(nullptr);
                posix_spawn_file_actions_t actions;
                int error = ::posix_spawn_file_actions_init(&actions);
                if (error)
                    return std::unexpected(
                        SProcessLaunchFailure{NativePreparation, NativeError(error)});
                struct SActions
                {
                    posix_spawn_file_actions_t* Value;
                    ~SActions()
                    {
                        (void)::posix_spawn_file_actions_destroy(Value);
                    }
                } actionsOwner{&actions};
                error =
                    ::posix_spawn_file_actions_addchdir_np(&actions, spec.WorkingDirectory.c_str());
                for (int fd = 0; fd < 3 && !error; ++fd)
                    error =
                        ::posix_spawn_file_actions_addopen(&actions, fd, "/dev/null", O_RDWR, 0);
                if (!error && endpoint)
                    error = ::posix_spawn_file_actions_adddup2(&actions, transferred.Value, 3);
                if (!error)
                    error = ::posix_spawn_file_actions_addclosefrom_np(&actions, endpoint ? 4 : 3);
                if (error)
                    return std::unexpected(
                        SProcessLaunchFailure{NativePreparation, NativeError(error)});
                posix_spawnattr_t attributes;
                error = ::posix_spawnattr_init(&attributes);
                if (error)
                    return std::unexpected(
                        SProcessLaunchFailure{NativePreparation, NativeError(error)});
                struct SAttributes
                {
                    posix_spawnattr_t* Value;
                    ~SAttributes()
                    {
                        (void)::posix_spawnattr_destroy(Value);
                    }
                } attributesOwner{&attributes};
                sigset_t mask{};
                if (::sigemptyset(&mask) != 0)
                    return std::unexpected(SProcessLaunchFailure{NativePreparation, NativeError()});
                error = ::posix_spawnattr_setsigmask(&attributes, &mask);
                if (!error)
                    error = ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK);
                if (error)
                    return std::unexpected(
                        SProcessLaunchFailure{NativePreparation, NativeError(error)});
                pid_t pid = 0;
                error = ::posix_spawn(&pid, spec.Executable.c_str(), &actions, &attributes,
                                      arguments.data(), environment.data());
                if (error)
                    return std::unexpected(SProcessLaunchFailure{Creation, NativeError(error)});
                const int fd = OpenPidfd(pid);
                if (fd < 0)
                {
                    const auto identityError = NativeError();
                    return std::unexpected(SProcessLaunchFailure{Identity, identityError, true,
                                                                 CollectWithoutPidfd(pid)});
                }
                NativeChild child;
                child.Id_ = static_cast<std::uint64_t>(pid);
                child.Fd_ = fd;
                return child;
#else
                (void)spec;
                (void)endpoint;
                return std::unexpected(SProcessLaunchFailure{NativePreparation, Unsupported()});
#endif
            }

            TResult<std::optional<SProcessExit>> Wait(execution::OptionalDeadline deadline) noexcept
            {
                if (!Id_)
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                if (Exit_)
                    return Exit_;
                for (;;)
                {
                    const int milliseconds = WaitMilliseconds(deadline);
#if defined(_WIN32)
                    const auto result = ::WaitForSingleObject(
                        Handle_, milliseconds < 0 ? INFINITE : static_cast<DWORD>(milliseconds));
                    if (result == WAIT_OBJECT_0)
                    {
                        DWORD code = 0;
                        if (!::GetExitCodeProcess(Handle_, &code))
                            return std::unexpected(NativeError());
                        Exit_ = SProcessExit{EProcessExitKind::NativeExitCode,
                                             static_cast<std::uint32_t>(code)};
                        return Exit_;
                    }
                    if (result != WAIT_TIMEOUT)
                        return std::unexpected(NativeError());
#elif defined(UE_DETAIL_PROCESS_LINUX)
                    pollfd descriptor{Fd_, POLLIN, 0};
                    const int result = ::poll(&descriptor, 1, milliseconds);
                    if (result < 0)
                    {
                        if (errno == EINTR)
                            continue;
                        return std::unexpected(NativeError());
                    }
                    if (result > 0)
                    {
                        if ((descriptor.revents & POLLIN) == 0)
                            return std::unexpected(std::make_error_code(std::errc::io_error));
                        // Linux may report pidfd readability before the exit is
                        // collectable. An empty nonblocking waitid is not an error.
                        // With a deadline, preserve bounded observation; without
                        // one, block for the exclusively owned child's receipt.
                        siginfo_t info{};
                        const int options = WEXITED | (deadline ? WNOHANG : 0);
                        if (::waitid(P_PIDFD, static_cast<id_t>(Fd_), &info, options) != 0)
                        {
                            if (errno == EINTR)
                                continue;
                            return std::unexpected(NativeError());
                        }
                        if (info.si_pid != 0)
                        {
                            Exit_ = SProcessExit{info.si_code == CLD_EXITED
                                                     ? EProcessExitKind::NativeExitCode
                                                     : EProcessExitKind::Signal,
                                                 static_cast<std::uint32_t>(info.si_status)};
                            return Exit_;
                        }
                    }
#else
                    (void)milliseconds;
                    return std::unexpected(Unsupported());
#endif
                    if (deadline && execution::MonotonicClock::now() >= *deadline)
                        return std::optional<SProcessExit>{};
                }
            }

            TResult<void> RequestTermination() noexcept
            {
                const auto observed = Wait(execution::MonotonicClock::now());
                if (!observed)
                    return std::unexpected(observed.error());
                if (*observed)
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
#if defined(_WIN32)
                if (!::TerminateProcess(Handle_, 1))
                    return std::unexpected(NativeError());
#elif defined(UE_DETAIL_PROCESS_LINUX)
                if (SignalPidfd(Fd_, SIGKILL) != 0)
                    return std::unexpected(NativeError());
#else
                return std::unexpected(Unsupported());
#endif
                return {};
            }

            TResult<void> Cleanup() noexcept
            {
                auto observed = Wait(execution::MonotonicClock::now());
                if (!observed)
                    return std::unexpected(observed.error());
                if (*observed)
                    return {};
                const auto termination = RequestTermination();
                // Natural exit may race the request. Confirm the outcome.
                if (!termination)
                {
                    auto deadline = execution::MonotonicClock::now();
#if defined(_WIN32)
                    // TerminateProcess can report access denied after natural
                    // exit begins but before the process object is signaled.
                    // Never treat that error itself as proof of termination.
                    if (termination.error() ==
                        std::error_code{ERROR_ACCESS_DENIED, std::system_category()})
                    {
                        deadline += std::chrono::seconds{1};
                    }
#endif
                    observed = Wait(deadline);
                    if (observed && *observed)
                        return {};
                    return std::unexpected(termination.error());
                }
                observed = Wait(std::nullopt);
                if (!observed)
                    return std::unexpected(observed.error());
                return {};
            }

            TResult<void> Release() noexcept
            {
                if (!Id_ || !Exit_)
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                Close();
                return {};
            }

        private:
            void Close() noexcept
            {
#if defined(_WIN32)
                if (Handle_)
                    ::CloseHandle(std::exchange(Handle_, nullptr));
#elif defined(UE_DETAIL_PROCESS_LINUX)
                if (Fd_ >= 0)
                    ::close(std::exchange(Fd_, -1));
#endif
                Id_ = 0;
            }
            std::uint64_t Id_ = 0;
            std::optional<SProcessExit> Exit_;
#if defined(_WIN32)
            HANDLE Handle_ = nullptr;
#elif defined(UE_DETAIL_PROCESS_LINUX)
            int Fd_ = -1;
#endif
        };
    } // namespace detail

    class ExternalProcess;

    class PreparedProcess final
    {
    public:
        PreparedProcess(const PreparedProcess&) = delete;
        PreparedProcess& operator=(const PreparedProcess&) = delete;
        PreparedProcess(PreparedProcess&&) noexcept = default;
        PreparedProcess& operator=(PreparedProcess&&) noexcept = default;

        static TResult<PreparedProcess> Prepare(SProcessSpecification spec, SProcessPolicy policy)
        {
            try
            {
                const auto validated = detail::Validate(spec);
                if (!validated)
                    return std::unexpected(validated.error());
                if (!detail::Admitted(spec, policy, EProcessAdmissionPhase::Preparation))
                    return std::unexpected(detail::Denied());
                return PreparedProcess{std::make_unique<SProcessSpecification>(std::move(spec))};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Spec_ != nullptr;
        }

    private:
        friend class ExternalProcess;
        explicit PreparedProcess(std::unique_ptr<SProcessSpecification> spec) noexcept
            : Spec_(std::move(spec))
        {
        }
        std::unique_ptr<SProcessSpecification> Spec_;
    };

    // Trusted direct child only. The caller must serialize operations and
    // preserve exclusive native collection and the admitted environment.
    // Destruction may block while terminating/collecting an abandoned child.
    class ExternalProcess final
    {
    public:
        ExternalProcess(const ExternalProcess&) = delete;
        ExternalProcess& operator=(const ExternalProcess&) = delete;
        ExternalProcess(ExternalProcess&&) noexcept = default;
        ExternalProcess& operator=(ExternalProcess&&) = delete;

        static std::expected<ExternalProcess, SProcessLaunchFailure>
        Launch(PreparedProcess prepared, SProcessPolicy policy)
        {
            return LaunchImpl(std::move(prepared), policy, nullptr, {});
        }

        // Consumes the endpoint even on refusal. Only the exact selected
        // endpoint is inherited; its native token is appended to argv.
        // The child must explicitly adopt it and clear inheritance.
        static std::expected<ExternalProcess, SProcessLaunchFailure>
        LaunchWithEndpoint(PreparedProcess prepared, SProcessPolicy policy,
                           boundary::LocalEndpoint endpoint, SEndpointTransferPolicy transferPolicy)
        {
            return LaunchImpl(std::move(prepared), policy, &endpoint, transferPolicy);
        }

    private:
        static std::expected<ExternalProcess, SProcessLaunchFailure>
        LaunchImpl(PreparedProcess prepared, SProcessPolicy policy,
                   const boundary::LocalEndpoint* endpoint, SEndpointTransferPolicy transferPolicy)
        {
            using enum EProcessLaunchPhase;
            if (!prepared.Spec_)
                return std::unexpected(
                    SProcessLaunchFailure{Admission, make_error_code(EErrorCode::InvalidState)});
            try
            {
                if (endpoint && !endpoint->HasValue())
                    return std::unexpected(SProcessLaunchFailure{Admission, detail::Invalid()});
                // Reserve the worst-case decimal native token in the existing
                // argument count and text budget before any native creation.
                if (endpoint)
                    prepared.Spec_->Arguments.emplace_back(20, '9');
                const auto valid = detail::Validate(*prepared.Spec_);
                if (endpoint)
                    prepared.Spec_->Arguments.pop_back();
                if (!valid)
                    return std::unexpected(SProcessLaunchFailure{Admission, valid.error()});
                if (!detail::Admitted(*prepared.Spec_, policy, EProcessAdmissionPhase::Launch) ||
                    !policy.Authorize(*prepared.Spec_, EProcessAdmissionPhase::Abandonment,
                                      policy.Context))
                    return std::unexpected(SProcessLaunchFailure{Admission, detail::Denied()});
                if (endpoint &&
                    (!policy.Authorize(*prepared.Spec_, EProcessAdmissionPhase::EndpointTransfer,
                                       policy.Context) ||
                     !transferPolicy.Authorize ||
                     !transferPolicy.Authorize(*prepared.Spec_, *endpoint, transferPolicy.Context)))
                    return std::unexpected(SProcessLaunchFailure{Admission, detail::Denied()});
                auto child = detail::NativeChild::Start(*prepared.Spec_, endpoint);
                if (!child)
                    return std::unexpected(child.error());
                return ExternalProcess{std::move(prepared.Spec_), std::move(*child)};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(SProcessLaunchFailure{
                    NativePreparation, std::make_error_code(std::errc::not_enough_memory)});
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(SProcessLaunchFailure{NativePreparation, error.code()});
            }
        }

    public:
        [[nodiscard]] std::uint64_t Id() const noexcept
        {
            return Child_.Id();
        }
        [[nodiscard]] TResult<std::optional<SProcessExit>> Observe() noexcept
        {
            return Child_.Wait(execution::MonotonicClock::now());
        }
        [[nodiscard]] TResult<std::optional<SProcessExit>>
        Wait(execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            return Child_.Wait(deadline);
        }
        [[nodiscard]] TResult<void> RequestTermination(SProcessPolicy policy) noexcept
        {
            if (!Spec_ || !Id())
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            if (!policy.Authorize ||
                !policy.Authorize(*Spec_, EProcessAdmissionPhase::Termination, policy.Context))
                return std::unexpected(detail::Denied());
            return Child_.RequestTermination();
        }
        [[nodiscard]] TResult<void> Cleanup() noexcept
        {
            return Child_.Cleanup();
        }
        [[nodiscard]] TResult<void> Release() noexcept
        {
            const auto released = Child_.Release();
            if (released)
                Spec_.reset();
            return released;
        }

    private:
        ExternalProcess(std::unique_ptr<SProcessSpecification> spec,
                        detail::NativeChild child) noexcept
            : Spec_(std::move(spec)), Child_(std::move(child))
        {
        }
        std::unique_ptr<SProcessSpecification> Spec_;
        detail::NativeChild Child_;
    };
} // namespace ue::process

#ifdef UE_DETAIL_PROCESS_LINUX
#undef UE_DETAIL_PROCESS_LINUX
#endif
