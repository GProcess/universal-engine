#pragma once

#include <ue/execution/FlowControl.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <span>
#include <stop_token>
#include <string>
#include <system_error>
#include <utility>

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
#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace ue::boundary
{
    // A native interruption may leave the exact transfer count unknown.
    // Transferred counts only confirmed bytes; an uncertain result is not
    // safe to resume as if the reported prefix were the entire transfer.
    struct SLocalTransferProgress
    {
        std::size_t Transferred = 0;
        execution::ETransferStop Stop = execution::ETransferStop::Completed;
        std::error_code Error{};
        bool ProgressKnown = true;
    };

    namespace detail
    {
        using execution::ETransferStop;

        [[nodiscard]] inline SLocalTransferProgress Failed(std::error_code error) noexcept
        {
            return {0, ETransferStop::Failed, error};
        }

        [[nodiscard]] inline SLocalTransferProgress Interrupted(bool cancelled) noexcept
        {
            return {0, cancelled ? ETransferStop::Cancelled : ETransferStop::Expired,
                    std::make_error_code(cancelled ? std::errc::operation_canceled
                                                   : std::errc::timed_out)};
        }

        [[nodiscard]] inline int WaitInterval(execution::OptionalDeadline deadline) noexcept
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
        using NativeEndpoint = HANDLE;
        inline const NativeEndpoint InvalidEndpoint = INVALID_HANDLE_VALUE;

        [[nodiscard]] inline std::error_code EndpointError(DWORD error = ::GetLastError()) noexcept
        {
            return {static_cast<int>(error), std::system_category()};
        }

        inline void CloseEndpoint(NativeEndpoint value) noexcept
        {
            if (value && value != InvalidEndpoint)
                (void)::CloseHandle(value);
        }

        [[nodiscard]] inline bool ValidEndpoint(NativeEndpoint value) noexcept
        {
            return value && value != InvalidEndpoint;
        }
#elif defined(__linux__)
        using NativeEndpoint = int;
        inline constexpr NativeEndpoint InvalidEndpoint = -1;

        [[nodiscard]] inline std::error_code EndpointError(int error = errno) noexcept
        {
            return {error, std::generic_category()};
        }

        inline void CloseEndpoint(NativeEndpoint value) noexcept
        {
            if (value >= 0)
                (void)::close(value);
        }

        [[nodiscard]] inline bool ValidEndpoint(NativeEndpoint value) noexcept
        {
            return value >= 0;
        }
#else
        using NativeEndpoint = int;
        inline constexpr NativeEndpoint InvalidEndpoint = -1;

        inline void CloseEndpoint(NativeEndpoint) noexcept
        {
        }

        [[nodiscard]] inline bool ValidEndpoint(NativeEndpoint) noexcept
        {
            return false;
        }
#endif

        class EndpointOwner final
        {
        public:
            explicit EndpointOwner(NativeEndpoint value = InvalidEndpoint) noexcept : Value(value)
            {
            }
            EndpointOwner(const EndpointOwner&) = delete;
            EndpointOwner& operator=(const EndpointOwner&) = delete;
            ~EndpointOwner()
            {
                CloseEndpoint(Value);
            }
            NativeEndpoint Release() noexcept
            {
                return std::exchange(Value, InvalidEndpoint);
            }
            NativeEndpoint Value;
        };

#if defined(_WIN32)
        [[nodiscard]] inline SLocalTransferProgress
        WindowsTransfer(HANDLE pipe, void* data, std::size_t size, bool write,
                        std::stop_token token, execution::OptionalDeadline deadline) noexcept
        {
            const EndpointOwner event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
            if (!ValidEndpoint(event.Value))
                return Failed(EndpointError());
            EndpointOwner cancelled{
                token.stop_possible() ? ::CreateEventW(nullptr, TRUE, FALSE, nullptr) : nullptr};
            if (token.stop_possible() && !ValidEndpoint(cancelled.Value))
                return Failed(EndpointError());
            const std::stop_callback stop{token, [&]() noexcept
                                          {
                                              if (cancelled.Value)
                                                  (void)::SetEvent(cancelled.Value);
                                          }};
            OVERLAPPED operation{};
            operation.hEvent = event.Value;
            const DWORD count = static_cast<DWORD>(
                std::min(size, static_cast<std::size_t>(std::numeric_limits<DWORD>::max())));
            DWORD transferred = 0;
            const BOOL immediate = write ? ::WriteFile(pipe, data, count, &transferred, &operation)
                                         : ::ReadFile(pipe, data, count, &transferred, &operation);
            if (immediate)
            {
                if (!::GetOverlappedResult(pipe, &operation, &transferred, FALSE))
                    return {0, ETransferStop::Failed, EndpointError(), false};
                const auto state = !write && transferred == 0 ? ETransferStop::EndOfStream
                                                              : ETransferStop::Completed;
                return {transferred, state, {}};
            }
            DWORD error = ::GetLastError();
            if (error == ERROR_IO_PENDING)
            {
                std::array<HANDLE, 2> events{event.Value, cancelled.Value};
                const DWORD total = cancelled.Value ? 2U : 1U;
                SLocalTransferProgress interrupted{};
                for (;;)
                {
                    const int interval = WaitInterval(deadline);
                    const DWORD result = ::WaitForMultipleObjects(
                        total, events.data(), FALSE,
                        interval < 0 ? INFINITE : static_cast<DWORD>(interval));
                    if (result == WAIT_OBJECT_0)
                        break;
                    if (result == WAIT_TIMEOUT &&
                        !execution::IsExpired(deadline, execution::MonotonicClock::now()))
                        continue;
                    if (result == WAIT_OBJECT_0 + 1)
                        interrupted = Interrupted(true);
                    else if (result == WAIT_TIMEOUT)
                        interrupted = Interrupted(false);
                    else
                        interrupted = Failed(EndpointError());
                    // The stack OVERLAPPED and caller buffer remain live until
                    // the operation actually completes, even after cancellation.
                    (void)::CancelIoEx(pipe, &operation);
                    break;
                }
                if (::GetOverlappedResult(pipe, &operation, &transferred, TRUE))
                    return {transferred,
                            !write && transferred == 0 ? ETransferStop::EndOfStream
                                                       : ETransferStop::Completed,
                            {}};
                error = ::GetLastError();
                if (error == ERROR_OPERATION_ABORTED && interrupted.Error)
                {
                    interrupted.ProgressKnown = false;
                    return interrupted;
                }
            }
            if (!write && (error == ERROR_BROKEN_PIPE || error == ERROR_PIPE_NOT_CONNECTED ||
                           error == ERROR_NO_DATA))
                return {transferred, ETransferStop::EndOfStream, {}};
            // A failed native overlapped transfer is not an exact prefix receipt.
            return {0, ETransferStop::Failed, EndpointError(error), false};
        }

        // Restrict creation to the current process token's user. The host
        // must preserve its own integrity and trusted same-user environment.
        [[nodiscard]] inline TResult<void> PipeSecurity(SECURITY_DESCRIPTOR& descriptor, ACL& acl,
                                                        std::size_t aclSize) noexcept
        {
            HANDLE rawToken = nullptr;
            if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &rawToken))
                return std::unexpected(EndpointError());
            const EndpointOwner token{rawToken};
            alignas(TOKEN_USER) std::array<std::byte, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE>
                storage{};
            DWORD size = 0;
            if (!::GetTokenInformation(token.Value, TokenUser, storage.data(),
                                       static_cast<DWORD>(storage.size()), &size))
                return std::unexpected(EndpointError());
            const auto* user = reinterpret_cast<const TOKEN_USER*>(storage.data());
            if (!::InitializeAcl(&acl, static_cast<DWORD>(aclSize), ACL_REVISION) ||
                !::AddAccessAllowedAce(&acl, ACL_REVISION, GENERIC_ALL, user->User.Sid) ||
                !::InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) ||
                !::SetSecurityDescriptorDacl(&descriptor, TRUE, &acl, FALSE) ||
                !::SetSecurityDescriptorControl(&descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED))
                return std::unexpected(EndpointError());
            return {};
        }
#elif defined(__linux__)
        [[nodiscard]] inline SLocalTransferProgress
        LinuxTransfer(int socket, void* data, std::size_t size, bool write, std::stop_token token,
                      execution::OptionalDeadline deadline) noexcept
        {
            const EndpointOwner wake{
                token.stop_possible() ? ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK) : -1};
            if (token.stop_possible() && !ValidEndpoint(wake.Value))
                return Failed(EndpointError());
            const std::stop_callback stop{token, [&]() noexcept
                                          {
                                              if (wake.Value >= 0)
                                              {
                                                  const std::uint64_t one = 1;
                                                  ssize_t result;
                                                  do
                                                      result =
                                                          ::write(wake.Value, &one, sizeof(one));
                                                  while (result < 0 && errno == EINTR);
                                              }
                                          }};
            const auto count =
                std::min(size, static_cast<std::size_t>(std::numeric_limits<ssize_t>::max()));
            for (;;)
            {
                const ssize_t result = write ? ::send(socket, data, count, MSG_NOSIGNAL)
                                             : ::recv(socket, data, count, 0);
                if (result >= 0)
                    return {static_cast<std::size_t>(result),
                            !write && result == 0 ? ETransferStop::EndOfStream
                                                  : ETransferStop::Completed,
                            {}};
                const int error = errno;
                if (error != EAGAIN && error != EWOULDBLOCK && error != EINTR)
                    return Failed(EndpointError(error));
                if (token.stop_requested())
                    return Interrupted(true);
                if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
                    return Interrupted(false);
                std::array<pollfd, 2> descriptors{
                    pollfd{socket, static_cast<short>(write ? POLLOUT : POLLIN), 0},
                    pollfd{wake.Value, POLLIN, 0}};
                const int ready =
                    ::poll(descriptors.data(), descriptors.size(), WaitInterval(deadline));
                if (ready < 0 && errno != EINTR)
                    return Failed(EndpointError());
                // Recheck actual I/O before reporting cancellation or expiry.
            }
        }
#endif
    } // namespace detail

    // One reader and one writer may operate concurrently. Each direction
    // must be serialized by its caller. Move/close/destruction require no
    // outstanding operations. Native identifiers are local, not wire data.
    class LocalEndpoint final
    {
    public:
        LocalEndpoint() noexcept = default;
        LocalEndpoint(const LocalEndpoint&) = delete;
        LocalEndpoint& operator=(const LocalEndpoint&) = delete;
        LocalEndpoint(LocalEndpoint&& other) noexcept
            : Value_(std::exchange(other.Value_, detail::InvalidEndpoint))
        {
        }
        LocalEndpoint& operator=(LocalEndpoint&& other) noexcept
        {
            if (this != &other)
            {
                Close();
                Value_ = std::exchange(other.Value_, detail::InvalidEndpoint);
            }
            return *this;
        }
        ~LocalEndpoint()
        {
            Close();
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return detail::ValidEndpoint(Value_);
        }

        void Close() noexcept
        {
            detail::CloseEndpoint(std::exchange(Value_, detail::InvalidEndpoint));
        }

        [[nodiscard]] detail::NativeEndpoint Native() const noexcept
        {
            return Value_;
        }

        // Only adopt a uniquely owned endpoint received through the
        // explicitly admitted native bootstrap. Arbitrary integer inputs
        // cannot establish ownership, overlapped mode or peer trust. On
        // failure the native resource remains owned by the caller.
        [[nodiscard]] static TResult<LocalEndpoint> Adopt(detail::NativeEndpoint value) noexcept
        {
            if (!detail::ValidEndpoint(value))
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
#if defined(_WIN32)
            if (::GetFileType(value) != FILE_TYPE_PIPE ||
                !::SetHandleInformation(value, HANDLE_FLAG_INHERIT, 0))
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
#elif defined(__linux__)
            int type = 0;
            socklen_t size = sizeof(type);
            sockaddr_storage address{};
            socklen_t addressSize = sizeof(address);
            const int flags = ::fcntl(value, F_GETFL);
            if (flags < 0 || (flags & O_NONBLOCK) == 0 ||
                ::getsockopt(value, SOL_SOCKET, SO_TYPE, &type, &size) != 0 ||
                type != SOCK_STREAM ||
                ::getsockname(value, reinterpret_cast<sockaddr*>(&address), &addressSize) != 0 ||
                address.ss_family != AF_UNIX ||
                ::getpeername(value, reinterpret_cast<sockaddr*>(&address), &addressSize) != 0 ||
                address.ss_family != AF_UNIX || ::fcntl(value, F_SETFD, FD_CLOEXEC) != 0)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
#else
            return std::unexpected(std::make_error_code(std::errc::not_supported));
#endif
            return LocalEndpoint{value};
        }

        [[nodiscard]] static TResult<std::array<LocalEndpoint, 2>> CreatePair()
        {
#if defined(_WIN32)
            try
            {
                static std::atomic_uint64_t sequence{0};
                const auto number = sequence.fetch_add(1, std::memory_order_relaxed);
                const auto name = std::wstring{L"\\\\.\\pipe\\ue-local-"} +
                                  std::to_wstring(::GetCurrentProcessId()) + L"-" +
                                  std::to_wstring(number);
                SECURITY_DESCRIPTOR descriptor{};
                alignas(ACL) std::array<std::byte, sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) +
                                                       SECURITY_MAX_SID_SIZE>
                    storage{};
                auto& acl = *reinterpret_cast<ACL*>(storage.data());
                const auto security = detail::PipeSecurity(descriptor, acl, storage.size());
                if (!security)
                    return std::unexpected(security.error());
                SECURITY_ATTRIBUTES attributes{static_cast<DWORD>(sizeof(SECURITY_ATTRIBUTES)),
                                               &descriptor, FALSE};
                detail::EndpointOwner server{::CreateNamedPipeW(
                    name.c_str(),
                    PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                    65536, 65536, 0, &attributes)};
                if (!detail::ValidEndpoint(server.Value))
                    return std::unexpected(detail::EndpointError());
                detail::EndpointOwner client{::CreateFileW(
                    name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                    FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                    nullptr)};
                if (!detail::ValidEndpoint(client.Value))
                    return std::unexpected(detail::EndpointError());
                // The client opened before ConnectNamedPipe. ERROR_PIPE_CONNECTED
                // is the normal result; any unexpectedly pending operation is
                // cancelled and drained before its stack storage is released.
                const detail::EndpointOwner event{::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
                if (!detail::ValidEndpoint(event.Value))
                    return std::unexpected(detail::EndpointError());
                OVERLAPPED operation{};
                operation.hEvent = event.Value;
                if (!::ConnectNamedPipe(server.Value, &operation))
                {
                    const DWORD error = ::GetLastError();
                    if (error == ERROR_IO_PENDING)
                    {
                        (void)::CancelIoEx(server.Value, &operation);
                        DWORD transferred = 0;
                        if (!::GetOverlappedResult(server.Value, &operation, &transferred, TRUE))
                            return std::unexpected(detail::EndpointError());
                    }
                    else if (error != ERROR_PIPE_CONNECTED)
                    {
                        return std::unexpected(detail::EndpointError(error));
                    }
                }
                // Verify both endpoints belong to this exact process before handoff.
                ULONG clientPid = 0;
                ULONG serverPid = 0;
                if (!::GetNamedPipeClientProcessId(server.Value, &clientPid) ||
                    !::GetNamedPipeServerProcessId(client.Value, &serverPid) ||
                    clientPid != ::GetCurrentProcessId() || serverPid != ::GetCurrentProcessId())
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                return std::array{LocalEndpoint{server.Release()}, LocalEndpoint{client.Release()}};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
#elif defined(__linux__)
            std::array<int, 2> descriptors{};
            if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0,
                             descriptors.data()) != 0)
                return std::unexpected(detail::EndpointError());
            return std::array{LocalEndpoint{descriptors[0]}, LocalEndpoint{descriptors[1]}};
#else
            return std::unexpected(std::make_error_code(std::errc::not_supported));
#endif
        }

        [[nodiscard]] SLocalTransferProgress
        Read(std::span<std::byte> output, std::stop_token token = {},
             execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            return Transfer(output.data(), output.size(), false, token, deadline);
        }

        [[nodiscard]] SLocalTransferProgress
        Write(std::span<const std::byte> input, std::stop_token token = {},
              execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            return Transfer(const_cast<std::byte*>(input.data()), input.size(), true, token,
                            deadline);
        }

    private:
        explicit LocalEndpoint(detail::NativeEndpoint value) noexcept : Value_(value)
        {
        }

        [[nodiscard]] SLocalTransferProgress Transfer(void* data, std::size_t size, bool write,
                                                      std::stop_token token,
                                                      execution::OptionalDeadline deadline) noexcept
        {
            if (!HasValue())
                return detail::Failed(std::make_error_code(std::errc::bad_file_descriptor));
            if (!size)
                return {};
#if defined(_WIN32)
            return detail::WindowsTransfer(Value_, data, size, write, token, deadline);
#elif defined(__linux__)
            return detail::LinuxTransfer(Value_, data, size, write, token, deadline);
#else
            (void)data;
            (void)write;
            (void)token;
            (void)deadline;
            return detail::Failed(std::make_error_code(std::errc::not_supported));
#endif
        }

        detail::NativeEndpoint Value_ = detail::InvalidEndpoint;
    };
} // namespace ue::boundary
