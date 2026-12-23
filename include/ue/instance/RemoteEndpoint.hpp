#pragma once

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(__linux__)
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <ue/boundary/LocalEndpoint.hpp>
#include <ue/instance/detail/RemoteTls.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <utility>

namespace ue::instance::remote
{
    using CertificatePin = detail::CertificatePin;
    using STlsCredentials = detail::STlsCredentials;

    enum class EAddressFamily
    {
        IPv4,
        IPv6
    };

    // Numeric addresses only. Port zero requests an ephemeral listening port.
    struct SAddress
    {
        EAddressFamily Family = EAddressFamily::IPv4;
        std::array<unsigned char, 16> Bytes{};
        std::uint16_t Port = 0;
        std::uint32_t Scope = 0;
    };

    namespace detail
    {
        inline constexpr std::size_t TlsBufferSize = 16384;
        inline constexpr std::size_t NetworkChunk = 4096;
        inline constexpr int Backlog = 8;

        [[nodiscard]] inline std::error_code Interrupted(execution::Deadline deadline,
                                                         std::stop_token stop) noexcept
        {
            if (stop.stop_requested())
                return std::make_error_code(std::errc::operation_canceled);
            if (execution::MonotonicClock::now() >= deadline)
                return std::make_error_code(std::errc::timed_out);
            return {};
        }

        [[nodiscard]] inline bool Bounded(execution::Deadline deadline) noexcept
        {
            const auto now = execution::MonotonicClock::now();
            const auto upper = execution::MakeDeadline(
                now,
                std::chrono::duration_cast<execution::MonotonicDuration>(std::chrono::seconds{60}));
            return upper && deadline > now && deadline <= *upper;
        }

        struct Lease
        {
            std::shared_ptr<std::atomic_bool> Flag;
            Lease() = default;
            explicit Lease(std::shared_ptr<std::atomic_bool> flag) noexcept : Flag(std::move(flag))
            {
            }
            Lease(const Lease&) = delete;
            Lease& operator=(const Lease&) = delete;
            Lease(Lease&& other) noexcept : Flag(std::move(other.Flag))
            {
            }
            ~Lease()
            {
                Release();
            }
            void Release() noexcept
            {
                if (Flag)
                    Flag->store(false, std::memory_order_release);
                Flag.reset();
            }
        };

#if defined(_WIN32) || defined(__linux__)
#if defined(_WIN32)
        using NativeSocket = SOCKET;
        using SocketLength = int;
        inline constexpr NativeSocket InvalidSocket = INVALID_SOCKET;
        inline int LastError() noexcept
        {
            return ::WSAGetLastError();
        }
        inline std::error_code SocketError(int value) noexcept
        {
            return {value, std::system_category()};
        }
        inline bool WouldBlock(int value) noexcept
        {
            return value == WSAEWOULDBLOCK;
        }
        inline bool Retry(int value) noexcept
        {
            return value == WSAEINTR;
        }
        inline bool Connecting(int value) noexcept
        {
            return WouldBlock(value) || value == WSAEINPROGRESS || Retry(value);
        }
        inline void CloseSocket(NativeSocket socket) noexcept
        {
            (void)::closesocket(socket);
        }
#else
        using NativeSocket = int;
        using SocketLength = socklen_t;
        inline constexpr NativeSocket InvalidSocket = -1;
        inline int LastError() noexcept
        {
            return errno;
        }
        inline std::error_code SocketError(int value) noexcept
        {
            return {value, std::generic_category()};
        }
        inline bool WouldBlock(int value) noexcept
        {
            return value == EAGAIN || value == EWOULDBLOCK;
        }
        inline bool Retry(int value) noexcept
        {
            return value == EINTR;
        }
        inline bool Connecting(int value) noexcept
        {
            return value == EINPROGRESS || WouldBlock(value) || Retry(value);
        }
        inline void CloseSocket(NativeSocket socket) noexcept
        {
            (void)::close(socket);
        }
#endif

        class Socket final
        {
        public:
            Socket() = default;
            Socket(const Socket&) = delete;
            Socket& operator=(const Socket&) = delete;
            Socket(Socket&& other) noexcept
                : Value_(std::exchange(other.Value_, InvalidSocket))
#if defined(_WIN32)
                  ,
                  Started_(std::exchange(other.Started_, false))
#endif
            {
            }
            ~Socket()
            {
                Close();
            }

            [[nodiscard]] NativeSocket Native() const noexcept
            {
                return Value_;
            }
            [[nodiscard]] bool HasValue() const noexcept
            {
                return Value_ != InvalidSocket;
            }

            void Close() noexcept
            {
                if (HasValue())
                    CloseSocket(std::exchange(Value_, InvalidSocket));
#if defined(_WIN32)
                if (std::exchange(Started_, false))
                    (void)::WSACleanup();
#endif
            }

            [[nodiscard]] static Result<Socket> Create(int family) noexcept
            {
                Socket result;
                if (const auto started = result.Start(); !started)
                    return std::unexpected(started.error());
#if defined(_WIN32)
                result.Value_ = ::WSASocketW(family, SOCK_STREAM, IPPROTO_TCP, nullptr, 0,
                                             WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
#else
                result.Value_ =
                    ::socket(family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, IPPROTO_TCP);
#endif
                if (!result.HasValue())
                    return std::unexpected(SocketError(LastError()));
                if (const auto configured = result.Configure(); !configured)
                    return std::unexpected(configured.error());
                return result;
            }

            [[nodiscard]] static Result<Socket> Adopt(NativeSocket value) noexcept
            {
                Socket result;
                result.Value_ = value;
                if (const auto started = result.Start(); !started)
                    return std::unexpected(started.error());
                if (const auto configured = result.Configure(); !configured)
                    return std::unexpected(configured.error());
                return result;
            }

            [[nodiscard]] Result<void> Wait(bool write, execution::Deadline deadline,
                                            std::stop_token stop) const noexcept
            {
                while (true)
                {
                    if (const auto error = Interrupted(deadline, stop); error)
                        return std::unexpected(error);
                    const auto timeout = std::min(10, boundary::detail::WaitInterval(deadline));
#if defined(_WIN32)
                    WSAPOLLFD descriptor{Value_,
                                         static_cast<short>(write ? POLLWRNORM : POLLRDNORM), 0};
                    const auto result = ::WSAPoll(&descriptor, 1, timeout);
#else
                    pollfd descriptor{Value_, static_cast<short>(write ? POLLOUT : POLLIN), 0};
                    const auto result = ::poll(&descriptor, 1, timeout);
#endif
                    if (result > 0)
                    {
                        if (descriptor.revents & POLLNVAL)
                            return Refuse(std::errc::bad_file_descriptor);
                        return {};
                    }
                    if (result < 0)
                    {
                        const auto error = LastError();
                        if (!Retry(error))
                            return std::unexpected(SocketError(error));
                    }
                }
            }

        private:
            [[nodiscard]] Result<void> Start() noexcept
            {
#if defined(_WIN32)
                WSADATA data{};
                const auto error = ::WSAStartup(MAKEWORD(2, 2), &data);
                if (error != 0)
                    return std::unexpected(SocketError(error));
                Started_ = true;
                if (data.wVersion != MAKEWORD(2, 2))
                    return Refuse(std::errc::not_supported);
#endif
                return {};
            }

            [[nodiscard]] Result<void> Configure() noexcept
            {
#if defined(_WIN32)
                u_long enabled = 1;
                if (::ioctlsocket(Value_, FIONBIO, &enabled) != 0)
                    return std::unexpected(SocketError(LastError()));
                if (!::SetHandleInformation(reinterpret_cast<HANDLE>(Value_), HANDLE_FLAG_INHERIT,
                                            0))
                    return std::unexpected(std::error_code{static_cast<int>(::GetLastError()),
                                                           std::system_category()});
#endif
                return {};
            }

            NativeSocket Value_ = InvalidSocket;
#if defined(_WIN32)
            bool Started_ = false;
#endif
        };

        struct SNativeAddress
        {
            sockaddr_storage Storage{};
            SocketLength Length = 0;
            int Family = 0;

            [[nodiscard]] const sockaddr* Pointer() const noexcept
            {
                return reinterpret_cast<const sockaddr*>(&Storage);
            }
        };

        [[nodiscard]] inline Result<SNativeAddress> Address(SAddress address, bool listen) noexcept
        {
            if (!listen && !address.Port)
                return Refuse(std::errc::invalid_argument);
            SNativeAddress result{};
            switch (address.Family)
            {
            case EAddressFamily::IPv4:
            {
                if (address.Scope || std::any_of(address.Bytes.begin() + 4, address.Bytes.end(),
                                                 [](unsigned char value) { return value != 0; }))
                    return Refuse(std::errc::invalid_argument);
                sockaddr_in native{};
                native.sin_family = AF_INET;
                native.sin_port = htons(address.Port);
                std::memcpy(&native.sin_addr, address.Bytes.data(), 4);
                std::memcpy(&result.Storage, &native, sizeof(native));
                result.Length = static_cast<SocketLength>(sizeof(native));
                result.Family = AF_INET;
                break;
            }
            case EAddressFamily::IPv6:
            {
                sockaddr_in6 native{};
                native.sin6_family = AF_INET6;
                native.sin6_port = htons(address.Port);
                native.sin6_scope_id = address.Scope;
                std::memcpy(&native.sin6_addr, address.Bytes.data(), 16);
                std::memcpy(&result.Storage, &native, sizeof(native));
                result.Length = static_cast<SocketLength>(sizeof(native));
                result.Family = AF_INET6;
                break;
            }
            default:
                return Refuse(std::errc::invalid_argument);
            }
            return result;
        }

        [[nodiscard]] inline Result<void> SetOption(const Socket& socket, int level, int option,
                                                    int value) noexcept
        {
            if (::setsockopt(socket.Native(), level, option, reinterpret_cast<const char*>(&value),
                             static_cast<SocketLength>(sizeof(value))) != 0)
                return std::unexpected(SocketError(LastError()));
            return {};
        }

        [[nodiscard]] inline Result<Socket>
        ConnectSocket(SAddress address, execution::Deadline deadline, std::stop_token stop) noexcept
        {
            const auto native = Address(address, false);
            if (!native)
                return std::unexpected(native.error());
            auto socket = Socket::Create(native->Family);
            if (!socket)
                return std::unexpected(socket.error());
            if (const auto error = Interrupted(deadline, stop); error)
                return std::unexpected(error);
            if (::connect(socket->Native(), native->Pointer(), native->Length) != 0)
            {
                const auto error = LastError();
                if (!Connecting(error))
                    return std::unexpected(SocketError(error));
                if (const auto waited = socket->Wait(true, deadline, stop); !waited)
                    return std::unexpected(waited.error());
                int pending = 0;
                SocketLength length = static_cast<SocketLength>(sizeof(pending));
                if (::getsockopt(socket->Native(), SOL_SOCKET, SO_ERROR,
                                 reinterpret_cast<char*>(&pending), &length) != 0)
                    return std::unexpected(SocketError(LastError()));
                if (pending)
                    return std::unexpected(SocketError(pending));
            }
            return socket;
        }

        [[nodiscard]] inline Result<Socket> AcceptSocket(const Socket& listener,
                                                         execution::Deadline deadline,
                                                         std::stop_token stop) noexcept
        {
            while (true)
            {
                if (const auto error = Interrupted(deadline, stop); error)
                    return std::unexpected(error);
#if defined(_WIN32)
                const auto accepted = ::accept(listener.Native(), nullptr, nullptr);
#else
                const auto accepted =
                    ::accept4(listener.Native(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
#endif
                if (accepted != InvalidSocket)
                    return Socket::Adopt(accepted);
                const auto error = LastError();
                if (Retry(error))
                    continue;
                if (!WouldBlock(error))
                    return std::unexpected(SocketError(error));
                if (const auto waited = listener.Wait(false, deadline, stop); !waited)
                    return std::unexpected(waited.error());
            }
        }
#endif
    } // namespace detail

#if defined(_WIN32) || defined(__linux__)
    // One serialized operation per connection; caller owns admission and lifetime.
    // The TLS memory BIO pair bounds encrypted buffering and avoids native socket
    // ownership ambiguity, blocking SSL calls and Linux SIGPIPE.
    class RemoteEndpoint final
    {
    public:
        RemoteEndpoint(const RemoteEndpoint&) = delete;
        RemoteEndpoint& operator=(const RemoteEndpoint&) = delete;

        [[nodiscard]] static detail::Result<std::unique_ptr<RemoteEndpoint>>
        Connect(SAddress address, STlsCredentials credentials, execution::Deadline deadline,
                std::stop_token stop = {})
        {
            if (!detail::Bounded(deadline))
                return detail::Refuse(std::errc::invalid_argument);
            auto socket = detail::ConnectSocket(address, deadline, stop);
            if (!socket)
                return std::unexpected(socket.error());
            return Open(std::move(*socket), {}, credentials, false, deadline, stop);
        }

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Socket_.HasValue() && Tls_ && Tls_->Authenticated();
        }

        [[nodiscard]] const CertificatePin& LocalPin() const noexcept
        {
            return LocalPin_;
        }
        [[nodiscard]] const CertificatePin& PeerPin() const noexcept
        {
            return PeerPin_;
        }
        [[nodiscard]] bool IsServer() const noexcept
        {
            return Server_;
        }
        [[nodiscard]] execution::Deadline Deadline() const noexcept
        {
            return Deadline_;
        }

        void Close() noexcept
        {
            Tls_.reset();
            Network_.reset();
            Socket_.Close();
            Lease_.Release();
        }

        [[nodiscard]] boundary::SLocalTransferProgress
        Read(std::span<std::byte> bytes, std::stop_token stop = {},
             execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            return Transfer([&] { return Tls_->Read(bytes); }, deadline, stop);
        }

        [[nodiscard]] boundary::SLocalTransferProgress
        Write(std::span<const std::byte> bytes, std::stop_token stop = {},
              execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            return Transfer([&] { return Tls_->Write(bytes); }, deadline, stop);
        }

    private:
        friend class RemoteListener;

        RemoteEndpoint(detail::Socket socket, detail::Lease lease, detail::Bio network,
                       std::unique_ptr<detail::TlsPeer> tls, CertificatePin local,
                       CertificatePin peer, bool server, execution::Deadline deadline) noexcept
            : Lease_(std::move(lease)), Socket_(std::move(socket)), Network_(std::move(network)),
              Tls_(std::move(tls)), LocalPin_(local), PeerPin_(peer), Server_(server),
              Deadline_(deadline)
        {
        }

        [[nodiscard]] static detail::Result<std::unique_ptr<RemoteEndpoint>>
        Open(detail::Socket socket, detail::Lease lease, STlsCredentials credentials, bool server,
             execution::Deadline deadline, std::stop_token stop)
        {
            if (const auto error = detail::Interrupted(deadline, stop); error)
                return std::unexpected(error);
            const auto local = detail::Pin(credentials.LocalCertificate);
            if (!local)
                return std::unexpected(local.error());
            BIO* inner = nullptr;
            BIO* outer = nullptr;
            const auto created =
                BIO_new_bio_pair(&inner, detail::TlsBufferSize, &outer, detail::TlsBufferSize);
            detail::Bio sslBio{inner, BIO_free_all};
            detail::Bio network{outer, BIO_free_all};
            if (created != 1)
                return detail::Refuse(std::errc::not_enough_memory);
            auto tls = detail::TlsPeer::Create(std::move(sslBio), credentials, server);
            if (!tls)
                return std::unexpected(tls.error());
            try
            {
                auto endpoint = std::unique_ptr<RemoteEndpoint>{new RemoteEndpoint{
                    std::move(socket), std::move(lease), std::move(network), std::move(*tls),
                    *local, credentials.PeerPin, server, deadline}};
                const auto authenticated = endpoint->Drive(
                    [&]() -> detail::Result<detail::STlsIo>
                    {
                        const auto step = endpoint->Tls_->Handshake();
                        if (!step)
                            return std::unexpected(step.error());
                        return detail::STlsIo{*step, 0};
                    },
                    deadline, stop);
                if (!authenticated)
                    return std::unexpected(authenticated.error());
                if (!endpoint->HasValue())
                    return detail::Refuse(std::errc::permission_denied);
                return endpoint;
            }
            catch (const std::bad_alloc&)
            {
                return detail::Refuse(std::errc::not_enough_memory);
            }
        }

        [[nodiscard]] detail::Result<bool> Flush(execution::Deadline deadline,
                                                 std::stop_token stop) noexcept
        {
            bool moved = false;
            while (BIO_ctrl_pending(Network_.get()) != 0)
            {
                std::array<std::byte, detail::NetworkChunk> bytes{};
                std::size_t count = 0;
                if (BIO_read_ex(Network_.get(), bytes.data(), bytes.size(), &count) != 1 || !count)
                    return detail::Refuse(std::errc::io_error);
                std::size_t sent = 0;
                while (sent < count)
                {
                    if (const auto error = detail::Interrupted(deadline, stop); error)
                        return std::unexpected(error);
#if defined(_WIN32)
                    const auto result =
                        ::send(Socket_.Native(), reinterpret_cast<const char*>(bytes.data() + sent),
                               static_cast<int>(count - sent), 0);
#else
                    const auto result =
                        ::send(Socket_.Native(), bytes.data() + sent, count - sent, MSG_NOSIGNAL);
#endif
                    if (result > 0)
                    {
                        sent += static_cast<std::size_t>(result);
                        moved = true;
                        continue;
                    }
                    if (result == 0)
                        return detail::Refuse(std::errc::connection_reset);
                    const auto error = detail::LastError();
                    if (detail::Retry(error))
                        continue;
                    if (!detail::WouldBlock(error))
                        return std::unexpected(detail::SocketError(error));
                    if (const auto waited = Socket_.Wait(true, deadline, stop); !waited)
                        return std::unexpected(waited.error());
                }
            }
            return moved;
        }

        [[nodiscard]] detail::Result<void> Feed(execution::Deadline deadline,
                                                std::stop_token stop) noexcept
        {
            std::array<std::byte, detail::NetworkChunk> bytes{};
            const auto room = std::min(bytes.size(), BIO_ctrl_get_write_guarantee(Network_.get()));
            if (!room)
                return detail::Refuse(std::errc::protocol_error);
            while (true)
            {
                if (const auto error = detail::Interrupted(deadline, stop); error)
                    return std::unexpected(error);
#if defined(_WIN32)
                const auto result = ::recv(Socket_.Native(), reinterpret_cast<char*>(bytes.data()),
                                           static_cast<int>(room), 0);
#else
                const auto result = ::recv(Socket_.Native(), bytes.data(), room, 0);
#endif
                if (result > 0)
                {
                    std::size_t written = 0;
                    const auto count = static_cast<std::size_t>(result);
                    if (BIO_write_ex(Network_.get(), bytes.data(), count, &written) != 1 ||
                        written != count)
                        return detail::Refuse(std::errc::io_error);
                    return {};
                }
                if (result == 0)
                    return detail::Refuse(std::errc::connection_reset);
                const auto error = detail::LastError();
                if (detail::Retry(error))
                    continue;
                if (!detail::WouldBlock(error))
                    return std::unexpected(detail::SocketError(error));
                if (const auto waited = Socket_.Wait(false, deadline, stop); !waited)
                    return std::unexpected(waited.error());
            }
        }

        template <typename Step>
        [[nodiscard]] detail::Result<std::size_t> Drive(Step step, execution::Deadline deadline,
                                                        std::stop_token stop) noexcept
        {
            while (true)
            {
                if (const auto error = detail::Interrupted(deadline, stop); error)
                    return std::unexpected(error);
                const auto progress = step();
                if (!progress)
                    return std::unexpected(progress.error());
                const auto flushed = Flush(deadline, stop);
                if (!flushed)
                    return std::unexpected(flushed.error());
                if (const auto error = detail::Interrupted(deadline, stop); error)
                    return std::unexpected(error);
                if (progress->Progress == detail::ETlsProgress::Complete)
                    return progress->Bytes;
                if (progress->Progress == detail::ETlsProgress::WantRead)
                {
                    if (const auto fed = Feed(deadline, stop); !fed)
                        return std::unexpected(fed.error());
                }
                else if (!*flushed)
                    return detail::Refuse(std::errc::protocol_error);
            }
        }

        template <typename Step>
        [[nodiscard]] boundary::SLocalTransferProgress
        Transfer(Step step, execution::OptionalDeadline deadline, std::stop_token stop) noexcept
        {
            using execution::ETransferStop;
            if (!HasValue())
                return boundary::detail::Failed(std::make_error_code(std::errc::not_connected));
            const auto until = deadline.value_or(Deadline_);
            if (until > Deadline_)
                return boundary::detail::Failed(std::make_error_code(std::errc::invalid_argument));
            if (const auto error = detail::Interrupted(until, stop); error)
            {
                Close();
                return boundary::detail::Interrupted(stop.stop_requested());
            }
            const auto result = Drive(step, until, stop);
            if (result)
                return {*result, ETransferStop::Completed, {}};
            Close();
            const auto error = result.error();
            const auto state = error == std::errc::operation_canceled ? ETransferStop::Cancelled
                               : error == std::errc::timed_out        ? ETransferStop::Expired
                                                                      : ETransferStop::Failed;
            // SSL or TCP may already have consumed bytes. Never allow resumption
            // of a partial application message or claim an unissued effect.
            return {0, state, error, false};
        }

        detail::Lease Lease_;
        detail::Socket Socket_;
        detail::Bio Network_;
        std::unique_ptr<detail::TlsPeer> Tls_;
        const CertificatePin LocalPin_;
        const CertificatePin PeerPin_;
        const bool Server_;
        const execution::Deadline Deadline_;
    };

    // Explicit listener, bounded kernel backlog and at most one accepted active
    // connection. No background worker, scanning, or automatic exposure.
    class RemoteListener final
    {
    public:
        RemoteListener(const RemoteListener&) = delete;
        RemoteListener& operator=(const RemoteListener&) = delete;

        [[nodiscard]] static detail::Result<std::unique_ptr<RemoteListener>> Open(SAddress address)
        {
            const auto native = detail::Address(address, true);
            if (!native)
                return std::unexpected(native.error());
            auto socket = detail::Socket::Create(native->Family);
            if (!socket)
                return std::unexpected(socket.error());
#if defined(_WIN32)
            if (const auto exclusive =
                    detail::SetOption(*socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
                !exclusive)
                return std::unexpected(exclusive.error());
#endif
            if (native->Family == AF_INET6)
            {
                if (const auto only = detail::SetOption(*socket, IPPROTO_IPV6, IPV6_V6ONLY, 1);
                    !only)
                    return std::unexpected(only.error());
            }
            if (::bind(socket->Native(), native->Pointer(), native->Length) != 0 ||
                ::listen(socket->Native(), detail::Backlog) != 0)
                return std::unexpected(detail::SocketError(detail::LastError()));
            sockaddr_storage actual{};
            detail::SocketLength length = static_cast<detail::SocketLength>(sizeof(actual));
            if (::getsockname(socket->Native(), reinterpret_cast<sockaddr*>(&actual), &length) != 0)
                return std::unexpected(detail::SocketError(detail::LastError()));
            if (native->Family == AF_INET)
            {
                sockaddr_in value{};
                std::memcpy(&value, &actual, sizeof(value));
                address.Port = ntohs(value.sin_port);
            }
            else
            {
                sockaddr_in6 value{};
                std::memcpy(&value, &actual, sizeof(value));
                address.Port = ntohs(value.sin6_port);
            }
            try
            {
                return std::unique_ptr<RemoteListener>{new RemoteListener{
                    std::move(*socket), address, std::make_shared<std::atomic_bool>(false)}};
            }
            catch (const std::bad_alloc&)
            {
                return detail::Refuse(std::errc::not_enough_memory);
            }
        }

        [[nodiscard]] SAddress BoundAddress() const noexcept
        {
            return Address_;
        }

        [[nodiscard]] detail::Result<std::unique_ptr<RemoteEndpoint>>
        Accept(STlsCredentials credentials, execution::Deadline deadline, std::stop_token stop = {})
        {
            if (!detail::Bounded(deadline))
                return detail::Refuse(std::errc::invalid_argument);
            if (Active_->exchange(true, std::memory_order_acq_rel))
                return detail::Refuse(std::errc::device_or_resource_busy);
            detail::Lease lease{Active_};
            auto socket = detail::AcceptSocket(Socket_, deadline, stop);
            if (!socket)
                return std::unexpected(socket.error());
            return RemoteEndpoint::Open(std::move(*socket), std::move(lease), credentials, true,
                                        deadline, stop);
        }

    private:
        RemoteListener(detail::Socket socket, SAddress address,
                       std::shared_ptr<std::atomic_bool> active) noexcept
            : Socket_(std::move(socket)), Address_(address), Active_(std::move(active))
        {
        }

        detail::Socket Socket_;
        const SAddress Address_;
        std::shared_ptr<std::atomic_bool> Active_;
    };
#endif
} // namespace ue::instance::remote
