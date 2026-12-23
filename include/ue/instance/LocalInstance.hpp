#pragma once

#include <ue/boundary/Frame.hpp>
#include <ue/boundary/LocalEndpoint.hpp>

#include <array>
#include <cstring>
#include <span>

#if defined(_WIN32)
#include <bcrypt.h>
#elif defined(__linux__)
#include <linux/if_alg.h>
#include <sys/random.h>
#include <sys/un.h>
#endif

namespace ue::instance
{
    using Identity = std::array<std::byte, 32>;
    using PairwiseSecret = std::array<std::byte, 32>;

    struct SInstance
    {
        Identity Logical{};
        Identity Incarnation{};
        std::uint64_t Process = 0;
        bool operator==(const SInstance&) const = default;
    };

    namespace detail
    {
        [[nodiscard]] inline bool Nonzero(const Identity& id) noexcept
        {
            return std::any_of(id.begin(), id.end(), [](std::byte b) { return b != std::byte{}; });
        }

        [[nodiscard]] inline std::unexpected<std::error_code>
        Refuse(std::errc error = std::errc::permission_denied) noexcept
        {
            return std::unexpected(std::make_error_code(error));
        }

        [[nodiscard]] inline std::uint64_t CurrentProcess() noexcept
        {
#if defined(_WIN32)
            return ::GetCurrentProcessId();
#elif defined(__linux__)
            return static_cast<std::uint64_t>(::getpid());
#else
            return 0;
#endif
        }

        [[nodiscard]] inline bool Valid(const SInstance& instance) noexcept
        {
            return Nonzero(instance.Logical) && Nonzero(instance.Incarnation) && instance.Process &&
                   instance.Process <= std::numeric_limits<std::uint32_t>::max();
        }

        [[nodiscard]] inline bool Distinct(const SInstance& local, const SInstance& peer) noexcept
        {
            return Valid(local) && Valid(peer) && local.Process == CurrentProcess() &&
                   local.Process != peer.Process && local.Incarnation != peer.Incarnation;
        }

        [[nodiscard]] inline bool BoundedDeadline(execution::Deadline deadline) noexcept
        {
            const auto now = execution::MonotonicClock::now();
            const auto upper = execution::MakeDeadline(
                now,
                std::chrono::duration_cast<execution::MonotonicDuration>(std::chrono::seconds{60}));
            return upper && deadline > now && deadline <= *upper;
        }

        [[nodiscard]] inline TResult<Identity> RandomIdentity() noexcept
        {
            Identity value{};
#if defined(_WIN32)
            if (::BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(value.data()),
                                  static_cast<ULONG>(value.size()),
                                  BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
                return Refuse(std::errc::io_error);
#elif defined(__linux__)
            const auto count = ::getrandom(value.data(), value.size(), GRND_NONBLOCK);
            if (count != static_cast<ssize_t>(value.size()))
                return Refuse(std::errc::io_error);
#else
            return Refuse(std::errc::not_supported);
#endif
            if (!Nonzero(value))
                return Refuse(std::errc::io_error);
            return value;
        }

        // Native HMAC-SHA-256 only; no home-grown primitive or weak fallback.
        [[nodiscard]] inline TResult<Identity> Mac(const PairwiseSecret& key,
                                                   std::span<const std::byte> bytes) noexcept
        {
            if (!Nonzero(key) || bytes.empty() || bytes.size() > 4096)
                return Refuse(std::errc::invalid_argument);
            Identity result{};
#if defined(_WIN32)
            struct SAlgorithm
            {
                BCRYPT_ALG_HANDLE Value = nullptr;
                ~SAlgorithm()
                {
                    if (Value)
                        (void)::BCryptCloseAlgorithmProvider(Value, 0);
                }
            } algorithm;
            if (::BCryptOpenAlgorithmProvider(&algorithm.Value, BCRYPT_SHA256_ALGORITHM, nullptr,
                                              BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
                return Refuse(std::errc::not_supported);
            struct SHash
            {
                BCRYPT_HASH_HANDLE Value = nullptr;
                ~SHash()
                {
                    if (Value)
                        (void)::BCryptDestroyHash(Value);
                }
            } hash;
            if (::BCryptCreateHash(algorithm.Value, &hash.Value, nullptr, 0,
                                   reinterpret_cast<PUCHAR>(const_cast<std::byte*>(key.data())),
                                   static_cast<ULONG>(key.size()), 0) < 0 ||
                ::BCryptHashData(hash.Value,
                                 reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data())),
                                 static_cast<ULONG>(bytes.size()), 0) < 0 ||
                ::BCryptFinishHash(hash.Value, reinterpret_cast<PUCHAR>(result.data()),
                                   static_cast<ULONG>(result.size()), 0) < 0)
                return Refuse(std::errc::io_error);
#elif defined(__linux__)
            const boundary::detail::EndpointOwner algorithm{
                ::socket(AF_ALG, SOCK_SEQPACKET | SOCK_CLOEXEC, 0)};
            if (algorithm.Value < 0)
                return std::unexpected(boundary::detail::EndpointError());
            sockaddr_alg address{};
            address.salg_family = AF_ALG;
            std::memcpy(address.salg_type, "hash", sizeof("hash"));
            std::memcpy(address.salg_name, "hmac(sha256)", sizeof("hmac(sha256)"));
            if (::bind(algorithm.Value, reinterpret_cast<const sockaddr*>(&address),
                       sizeof(address)) != 0 ||
                ::setsockopt(algorithm.Value, SOL_ALG, ALG_SET_KEY, key.data(),
                             static_cast<socklen_t>(key.size())) != 0)
                return std::unexpected(boundary::detail::EndpointError());
            const boundary::detail::EndpointOwner operation{
                ::accept4(algorithm.Value, nullptr, nullptr, SOCK_CLOEXEC)};
            if (operation.Value < 0)
                return std::unexpected(boundary::detail::EndpointError());
            if (::send(operation.Value, bytes.data(), bytes.size(), MSG_NOSIGNAL) !=
                    static_cast<ssize_t>(bytes.size()) ||
                ::recv(operation.Value, result.data(), result.size(), 0) !=
                    static_cast<ssize_t>(result.size()))
                return Refuse(std::errc::io_error);
#else
            return Refuse(std::errc::not_supported);
#endif
            return result;
        }

        [[nodiscard]] inline bool EqualMac(const Identity& expected,
                                           std::span<const std::byte> actual) noexcept
        {
            if (actual.size() != expected.size())
                return false;
            unsigned int difference = 0;
            const volatile std::byte* observed = actual.data();
            for (std::size_t i = 0; i < expected.size(); ++i)
                difference |= std::to_integer<unsigned int>(expected[i] ^ observed[i]);
            return difference == 0;
        }

        [[nodiscard]] inline TResult<void> CheckNative(boundary::detail::NativeEndpoint endpoint,
                                                       const SInstance& local,
                                                       const SInstance& peer, bool server) noexcept
        {
            if (!Distinct(local, peer))
                return Refuse();
#if defined(_WIN32)
            ULONG peerPid = 0;
            const BOOL identified = server ? ::GetNamedPipeClientProcessId(endpoint, &peerPid)
                                           : ::GetNamedPipeServerProcessId(endpoint, &peerPid);
            if (!identified || peerPid != peer.Process)
                return Refuse();
#elif defined(__linux__)
            (void)server;
            ucred credentials{};
            socklen_t size = sizeof(credentials);
            if (::getsockopt(endpoint, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0 ||
                size != sizeof(credentials) || credentials.pid <= 0 ||
                static_cast<std::uint64_t>(credentials.pid) != peer.Process ||
                credentials.uid != ::geteuid())
                return Refuse();
#else
            (void)endpoint;
            (void)server;
            return Refuse(std::errc::not_supported);
#endif
            return {};
        }

        [[nodiscard]] inline std::array<char, 64> Hex(const Identity& id) noexcept
        {
            constexpr char digits[] = "0123456789abcdef";
            std::array<char, 64> out{};
            for (std::size_t i = 0; i < id.size(); ++i)
            {
                const auto n = std::to_integer<unsigned int>(id[i]);
                out[2 * i] = digits[n >> 4U];
                out[2 * i + 1] = digits[n & 15U];
            }
            return out;
        }

#if defined(_WIN32)
        [[nodiscard]] inline auto Address(const Identity& incarnation) noexcept
        {
            constexpr wchar_t prefix[] = L"\\\\.\\pipe\\ue-instance-";
            std::array<wchar_t, std::size(prefix) + 64> name{};
            std::copy_n(prefix, std::size(prefix) - 1, name.begin());
            const auto hex = Hex(incarnation);
            std::copy(hex.begin(), hex.end(), name.begin() + std::size(prefix) - 1);
            return name;
        }
#elif defined(__linux__)
        struct SAddress
        {
            sockaddr_un Value{};
            socklen_t Size = 0;
        };

        [[nodiscard]] inline SAddress Address(const Identity& incarnation) noexcept
        {
            SAddress address{};
            address.Value.sun_family = AF_UNIX;
            constexpr char prefix[] = "ue-instance-";
            const auto hex = Hex(incarnation);
            // Abstract namespace: no filesystem entry, no unlink race.
            std::copy_n(prefix, sizeof(prefix) - 1, address.Value.sun_path + 1);
            std::copy(hex.begin(), hex.end(), address.Value.sun_path + sizeof(prefix));
            address.Size = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + sizeof(prefix) +
                                                  hex.size());
            return address;
        }

        [[nodiscard]] inline TResult<void> WaitNative(int fd, short events,
                                                      execution::Deadline deadline) noexcept
        {
            while (!execution::IsExpired(deadline, execution::MonotonicClock::now()))
            {
                pollfd descriptor{fd, events, 0};
                const auto ready = ::poll(&descriptor, 1, boundary::detail::WaitInterval(deadline));
                if (ready > 0)
                    return {};
                if (ready < 0 && errno != EINTR)
                    return std::unexpected(boundary::detail::EndpointError());
            }
            return Refuse(std::errc::timed_out);
        }
#endif

        [[nodiscard]] inline TResult<boundary::LocalEndpoint>
        FinishConnection(boundary::detail::EndpointOwner& native, const SInstance& local,
                         const SInstance& peer, bool server, execution::Deadline deadline) noexcept
        {
            if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
                return Refuse(std::errc::timed_out);
            if (const auto checked = CheckNative(native.Value, local, peer, server); !checked)
                return std::unexpected(checked.error());
            auto endpoint = boundary::LocalEndpoint::Adopt(native.Value);
            if (endpoint)
                (void)native.Release();
            return endpoint;
        }
    } // namespace detail

    [[nodiscard]] inline TResult<SInstance> NewInstance(const Identity& logical) noexcept
    {
        if (!detail::Nonzero(logical) || !detail::CurrentProcess())
            return detail::Refuse(std::errc::invalid_argument);
        const auto incarnation = detail::RandomIdentity();
        if (!incarnation)
            return std::unexpected(incarnation.error());
        return SInstance{logical, *incarnation, detail::CurrentProcess()};
    }

    // Public discovery bytes carry no credential or authority. Require this
    // exact format and version before using a trusted descriptor.
    inline constexpr std::size_t PublicationSize = 80;
    using Publication = std::array<std::byte, PublicationSize>;

    [[nodiscard]] inline TResult<Publication> EncodePublication(const SInstance& instance) noexcept
    {
        if (!detail::Valid(instance))
            return detail::Refuse(std::errc::invalid_argument);
        Publication out{std::byte{0x55}, std::byte{0x45}, std::byte{0x49}, std::byte{0x50},
                        std::byte{0},    std::byte{1},    std::byte{0},    std::byte{0}};
        std::copy(instance.Logical.begin(), instance.Logical.end(), out.begin() + 8);
        std::copy(instance.Incarnation.begin(), instance.Incarnation.end(), out.begin() + 40);
        boundary::detail::WriteUnsigned(std::span{out}.last(8), instance.Process);
        return out;
    }

    [[nodiscard]] inline TResult<SInstance>
    DecodePublication(std::span<const std::byte> bytes) noexcept
    {
        constexpr std::array header{std::byte{0x55}, std::byte{0x45}, std::byte{0x49},
                                    std::byte{0x50}, std::byte{0},    std::byte{1},
                                    std::byte{0},    std::byte{0}};
        if (bytes.size() != PublicationSize ||
            !std::equal(header.begin(), header.end(), bytes.begin()))
            return detail::Refuse(std::errc::protocol_error);
        SInstance instance{};
        std::copy_n(bytes.begin() + 8, 32, instance.Logical.begin());
        std::copy_n(bytes.begin() + 40, 32, instance.Incarnation.begin());
        instance.Process = boundary::detail::ReadUnsigned(bytes.last(8));
        if (!detail::Valid(instance))
            return detail::Refuse(std::errc::invalid_argument);
        return instance;
    }

    // One-shot explicitly published rendezvous. No registry or background worker.
    // Caller serializes access and preserves the exact trusted local descriptor.
    class LocalListener final
    {
    public:
        LocalListener(const LocalListener&) = delete;
        LocalListener& operator=(const LocalListener&) = delete;
        LocalListener(LocalListener&& other) noexcept
            : Native_(std::exchange(other.Native_, boundary::detail::InvalidEndpoint)),
              Local_(other.Local_)
        {
        }
        LocalListener& operator=(LocalListener&&) = delete;
        ~LocalListener()
        {
            boundary::detail::CloseEndpoint(Native_);
        }

        [[nodiscard]] static TResult<LocalListener> Open(const SInstance& local) noexcept
        {
            if (!detail::Valid(local) || local.Process != detail::CurrentProcess())
                return detail::Refuse();
#if defined(_WIN32)
            const auto name = detail::Address(local.Incarnation);
            SECURITY_DESCRIPTOR descriptor{};
            alignas(ACL) std::array<std::byte, sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) +
                                                   SECURITY_MAX_SID_SIZE>
                storage{};
            auto& acl = *reinterpret_cast<ACL*>(storage.data());
            if (const auto security =
                    boundary::detail::PipeSecurity(descriptor, acl, storage.size());
                !security)
                return std::unexpected(security.error());
            SECURITY_ATTRIBUTES attributes{static_cast<DWORD>(sizeof(SECURITY_ATTRIBUTES)),
                                           &descriptor, FALSE};
            boundary::detail::EndpointOwner native{::CreateNamedPipeW(
                name.data(),
                PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                4096, 4096, 0, &attributes)};
            if (!boundary::detail::ValidEndpoint(native.Value))
                return std::unexpected(boundary::detail::EndpointError());
#elif defined(__linux__)
            boundary::detail::EndpointOwner native{
                ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)};
            const auto address = detail::Address(local.Incarnation);
            if (native.Value < 0 ||
                ::bind(native.Value, reinterpret_cast<const sockaddr*>(&address.Value),
                       address.Size) != 0 ||
                ::listen(native.Value, 1) != 0)
                return std::unexpected(boundary::detail::EndpointError());
#else
            return detail::Refuse(std::errc::not_supported);
#endif
#if defined(_WIN32) || defined(__linux__)
            return LocalListener{native.Release(), local};
#endif
        }

        [[nodiscard]] TResult<SInstance> Publish() const noexcept
        {
            if (!boundary::detail::ValidEndpoint(Native_))
                return detail::Refuse(std::errc::not_connected);
            return Local_;
        }

        // Consumes the rendezvous on all outcomes, including refused peers.
        [[nodiscard]] TResult<boundary::LocalEndpoint> Accept(const SInstance& peer,
                                                              execution::Deadline deadline) noexcept
        {
            boundary::detail::EndpointOwner listener{
                std::exchange(Native_, boundary::detail::InvalidEndpoint)};
            if (!boundary::detail::ValidEndpoint(listener.Value) || !detail::Distinct(Local_, peer))
                return detail::Refuse();
            if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
                return detail::Refuse(std::errc::timed_out);
            if (!detail::BoundedDeadline(deadline))
                return detail::Refuse(std::errc::invalid_argument);
#if defined(_WIN32)
            const boundary::detail::EndpointOwner event{
                ::CreateEventW(nullptr, TRUE, FALSE, nullptr)};
            if (!boundary::detail::ValidEndpoint(event.Value))
                return std::unexpected(boundary::detail::EndpointError());
            OVERLAPPED operation{};
            operation.hEvent = event.Value;
            if (!::ConnectNamedPipe(listener.Value, &operation))
            {
                const DWORD error = ::GetLastError();
                if (error == ERROR_IO_PENDING)
                {
                    const auto waited = ::WaitForSingleObject(
                        event.Value, static_cast<DWORD>(boundary::detail::WaitInterval(deadline)));
                    DWORD transferred = 0;
                    if (waited != WAIT_OBJECT_0)
                    {
                        const auto failure = waited == WAIT_TIMEOUT
                                                 ? std::make_error_code(std::errc::timed_out)
                                                 : boundary::detail::EndpointError();
                        (void)::CancelIoEx(listener.Value, &operation);
                        (void)::GetOverlappedResult(listener.Value, &operation, &transferred, TRUE);
                        return std::unexpected(failure);
                    }
                    if (!::GetOverlappedResult(listener.Value, &operation, &transferred, FALSE))
                        return std::unexpected(boundary::detail::EndpointError());
                }
                else if (error != ERROR_PIPE_CONNECTED)
                    return std::unexpected(boundary::detail::EndpointError(error));
            }
            return detail::FinishConnection(listener, Local_, peer, true, deadline);
#elif defined(__linux__)
            for (;;)
            {
                if (const auto waited = detail::WaitNative(listener.Value, POLLIN, deadline);
                    !waited)
                    return std::unexpected(waited.error());
                boundary::detail::EndpointOwner connection{
                    ::accept4(listener.Value, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK)};
                if (connection.Value >= 0)
                    return detail::FinishConnection(connection, Local_, peer, true, deadline);
                if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                    return std::unexpected(boundary::detail::EndpointError());
            }
#else
            return detail::Refuse(std::errc::not_supported);
#endif
        }

    private:
        LocalListener(boundary::detail::NativeEndpoint native, SInstance local) noexcept
            : Native_(native), Local_(local)
        {
        }

        boundary::detail::NativeEndpoint Native_;
        const SInstance Local_;
    };

    [[nodiscard]] inline TResult<boundary::LocalEndpoint>
    Connect(const SInstance& local, const SInstance& published,
            execution::Deadline deadline) noexcept
    {
        if (!detail::Distinct(local, published))
            return detail::Refuse();
        if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
            return detail::Refuse(std::errc::timed_out);
        if (!detail::BoundedDeadline(deadline))
            return detail::Refuse(std::errc::invalid_argument);
#if defined(_WIN32)
        const auto name = detail::Address(published.Incarnation);
        boundary::detail::EndpointOwner native{::CreateFileW(
            name.data(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr)};
        if (!boundary::detail::ValidEndpoint(native.Value))
            return std::unexpected(boundary::detail::EndpointError());
#elif defined(__linux__)
        boundary::detail::EndpointOwner native{
            ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)};
        if (native.Value < 0)
            return std::unexpected(boundary::detail::EndpointError());
        const auto address = detail::Address(published.Incarnation);
        if (::connect(native.Value, reinterpret_cast<const sockaddr*>(&address.Value),
                      address.Size) != 0)
        {
            if (errno != EINPROGRESS)
                return std::unexpected(boundary::detail::EndpointError());
            if (const auto waited = detail::WaitNative(native.Value, POLLOUT, deadline); !waited)
                return std::unexpected(waited.error());
            int error = 0;
            socklen_t size = sizeof(error);
            if (::getsockopt(native.Value, SOL_SOCKET, SO_ERROR, &error, &size) != 0)
                return std::unexpected(boundary::detail::EndpointError());
            if (size != sizeof(error) || error)
                return std::unexpected(boundary::detail::EndpointError(error ? error : EIO));
        }
#else
        return detail::Refuse(std::errc::not_supported);
#endif
#if defined(_WIN32) || defined(__linux__)
        return detail::FinishConnection(native, local, published, false, deadline);
#endif
    }
} // namespace ue::instance
