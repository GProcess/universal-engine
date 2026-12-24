#pragma once

#include <ue/instance/LocalSession.hpp>
#include <ue/instance/RemoteEndpoint.hpp>
#include <ue/instance/detail/SessionMessage.hpp>

#include <openssl/rand.h>

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>

namespace ue::instance::remote
{
    namespace wire = process::interaction;

    inline constexpr SVersion RemoteProfileV1{1, 0, 0};

    struct SRemoteIdentity
    {
        Identity Logical{};
        Identity Incarnation{};
        CertificatePin Certificate{};
        bool operator==(const SRemoteIdentity&) const = default;
    };

    // The logical identity and its certificate association are host-provisioned.
    // A restart creates a fresh incarnation; it does not enroll a new peer.
    [[nodiscard]] inline TResult<SRemoteIdentity> NewIdentity(Identity logical,
                                                              X509* certificate) noexcept
    {
        const auto pin = detail::Pin(certificate);
        if (!ue::instance::detail::Nonzero(logical) || !pin)
            return detail::Refuse(std::errc::invalid_argument);
        Identity incarnation{};
        if (RAND_bytes(reinterpret_cast<unsigned char*>(incarnation.data()),
                       static_cast<int>(incarnation.size())) != 1 ||
            !ue::instance::detail::Nonzero(incarnation))
            return detail::Refuse(std::errc::io_error);
        return SRemoteIdentity{logical, incarnation, *pin};
    }

    using RemoteAuthorize = bool (*)(const SRemoteIdentity&, const SRemoteIdentity&,
                                     const wire::SDescriptionView&, EPhase, void*) noexcept;

    struct SRemotePolicy
    {
        RemoteAuthorize Authorize = nullptr;
        void* Context = nullptr;
    };

    struct SRemoteLimits
    {
        std::uint32_t Requests = 0;
        execution::Deadline Deadline{};
    };

    struct SRemoteFailure
    {
        EOutcome Outcome;
        std::error_code Error;
    };

    struct SRemoteServeReceipt
    {
        std::uint64_t Request;
        EOutcome Outcome;
    };

#if defined(_WIN32) || defined(__linux__)
    namespace detail
    {
        using boundary::DecodeFrame;
        using boundary::DefaultBodyLimit;
        using boundary::FrameHeaderSize;
        using boundary::InspectHeader;
        using boundary::SLocalTransferProgress;
        using ue::instance::detail::Argument;
        using ue::instance::detail::Matches;
        using Description = std::array<std::byte, wire::DescriptionSize>;

        inline constexpr std::size_t BodyLimit = 1024;
        inline constexpr std::string_view Protocol = "ue.instance.remote";
        inline constexpr std::size_t IdentitySize = 96;
        inline constexpr std::size_t NegotiationSize = 2 * IdentitySize + wire::DescriptionSize + 4;

        [[nodiscard]] inline bool Valid(const SRemoteIdentity& identity) noexcept
        {
            return ue::instance::detail::Nonzero(identity.Logical) &&
                   ue::instance::detail::Nonzero(identity.Incarnation) &&
                   std::any_of(identity.Certificate.begin(), identity.Certificate.end(),
                               [](unsigned char byte) { return byte != 0; });
        }

        [[nodiscard]] inline bool Distinct(const SRemoteIdentity& local,
                                           const SRemoteIdentity& peer) noexcept
        {
            return Valid(local) && Valid(peer) && local.Logical != peer.Logical &&
                   local.Incarnation != peer.Incarnation && local.Certificate != peer.Certificate;
        }

        [[nodiscard]] inline bool ValidLimits(SRemoteLimits limits) noexcept
        {
            return ue::instance::detail::ValidLimits({limits.Requests, limits.Deadline});
        }

        enum class EMessage : std::uint8_t
        {
            Hello = 1,
            Challenge = 2,
            Finish = 4,
            Invoke = 5,
            Result = 6,
            Refused = 7,
            Uncertain = 8
        };

        [[nodiscard]] inline std::size_t PayloadSize(EMessage kind) noexcept
        {
            switch (kind)
            {
            case EMessage::Hello:
            case EMessage::Challenge:
            case EMessage::Finish:
                return NegotiationSize;
            case EMessage::Invoke:
            case EMessage::Result:
                return 16;
            case EMessage::Refused:
            case EMessage::Uncertain:
                return 8;
            }
            return 0;
        }

        // Same portable frame inspection and exact transfer semantics as the
        // local framed endpoint; the TLS stream is serialized in both directions.
        class RemoteFramedEndpoint final
        {
        public:
            explicit RemoteFramedEndpoint(std::unique_ptr<RemoteEndpoint> endpoint,
                                          std::size_t limit = DefaultBodyLimit) noexcept
                : Endpoint_(std::move(endpoint)), Limit_(limit)
            {
            }

            RemoteFramedEndpoint(const RemoteFramedEndpoint&) = delete;
            RemoteFramedEndpoint& operator=(const RemoteFramedEndpoint&) = delete;

            [[nodiscard]] bool HasValue() const noexcept
            {
                return Endpoint_ && Endpoint_->HasValue() && boundary::detail::ValidLimit(Limit_) &&
                       !Failed_.load(std::memory_order_acquire);
            }

            void Close() noexcept
            {
                if (Endpoint_)
                    Endpoint_->Close();
            }

            [[nodiscard]] SLocalTransferProgress
            Send(std::span<const std::byte> encoded, std::stop_token token = {},
                 execution::OptionalDeadline deadline = std::nullopt) noexcept
            {
                if (!HasValue())
                    return boundary::detail::Failed(std::make_error_code(std::errc::not_connected));
                return boundary::detail::SendFrame(*Endpoint_, encoded, Limit_, Failed_, token,
                                                   deadline);
            }

            // The vector is empty on refusal/interruption. A complete structural
            // frame is returned, not an implicitly interpreted business value.
            [[nodiscard]] SLocalTransferProgress
            Receive(std::vector<std::byte>& output, std::stop_token token = {},
                    execution::OptionalDeadline deadline = std::nullopt)
            {
                output.clear();
                if (!HasValue())
                    return boundary::detail::Failed(std::make_error_code(std::errc::not_connected));
                return boundary::detail::ReceiveFrame(*Endpoint_, output, Limit_, Failed_, token,
                                                      deadline);
            }

        private:
            std::unique_ptr<RemoteEndpoint> Endpoint_;
            const std::size_t Limit_;
            std::atomic_bool Failed_{false};
        };

        [[nodiscard]] inline std::error_code
        TransferError(const boundary::SLocalTransferProgress& progress) noexcept
        {
            return progress.Error ? progress.Error
                                  : std::make_error_code(std::errc::connection_reset);
        }

        [[nodiscard]] inline boundary::SLocalTransferProgress
        Send(RemoteFramedEndpoint& channel, EMessage kind, std::span<const std::byte> bytes,
             execution::Deadline deadline, std::stop_token stop) noexcept
        {
            if (const auto interrupted = Interrupted(deadline, stop); interrupted)
                return boundary::detail::Failed(interrupted);
            std::array<std::byte, boundary::FrameHeaderSize + BodyLimit> frame{};
            const auto encoded = ue::instance::detail::EncodeSessionMessage<NegotiationSize + 1>(
                kind, bytes, PayloadSize(kind), Protocol, RemoteProfileV1, frame, BodyLimit);
            if (!encoded)
                return boundary::detail::Failed(encoded.error());
            return channel.Send(std::span{frame}.first(*encoded), stop, deadline);
        }

        struct SMessage
        {
            EMessage Kind;
            std::span<const std::byte> Bytes;
        };

        [[nodiscard]] inline TResult<SMessage> Receive(RemoteFramedEndpoint& channel,
                                                       std::vector<std::byte>& storage,
                                                       execution::Deadline deadline,
                                                       std::stop_token stop)
        {
            if (const auto interrupted = Interrupted(deadline, stop); interrupted)
                return std::unexpected(interrupted);
            const auto received = channel.Receive(storage, stop, deadline);
            if (received.Stop != execution::ETransferStop::Completed)
                return std::unexpected(TransferError(received));
            if (const auto interrupted = Interrupted(deadline, stop); interrupted)
                return std::unexpected(interrupted);
            return ue::instance::detail::DecodeSessionMessage<SMessage>(storage, Protocol,
                                                                        BodyLimit, PayloadSize);
        }

        using Negotiation = std::array<std::byte, NegotiationSize>;

        inline void WriteIdentity(std::span<std::byte> bytes,
                                  const SRemoteIdentity& identity) noexcept
        {
            std::copy(identity.Logical.begin(), identity.Logical.end(), bytes.begin());
            std::copy(identity.Incarnation.begin(), identity.Incarnation.end(), bytes.begin() + 32);
            const auto pin = std::as_bytes(std::span{identity.Certificate});
            std::copy(pin.begin(), pin.end(), bytes.begin() + 64);
        }

        [[nodiscard]] inline Negotiation MakeNegotiation(const SRemoteIdentity& client,
                                                         const SRemoteIdentity& server,
                                                         const Description& description,
                                                         std::uint32_t requests) noexcept
        {
            Negotiation bytes{};
            WriteIdentity(std::span{bytes}.first(IdentitySize), client);
            WriteIdentity(std::span{bytes}.subspan(IdentitySize, IdentitySize), server);
            std::copy(description.begin(), description.end(), bytes.begin() + 2 * IdentitySize);
            boundary::detail::WriteUnsigned(std::span{bytes}.last(4), requests);
            return bytes;
        }

        [[nodiscard]] inline bool Allowed(SRemotePolicy policy, const SRemoteIdentity& local,
                                          const SRemoteIdentity& peer,
                                          const Description& description, EPhase phase) noexcept
        {
            const auto decoded = wire::DecodeDescription(description);
            return decoded && policy.Authorize &&
                   policy.Authorize(local, peer, *decoded, phase, policy.Context);
        }

        // TLS already proves possession of each configured certificate key.
        // Confirm both explicitly provisioned identities, roles, exact M03
        // description and quota within this non-resumable authenticated stream.
        [[nodiscard]] inline TResult<void>
        Negotiate(RemoteFramedEndpoint& channel, const SRemoteIdentity& local,
                  const SRemoteIdentity& peer, bool server, const Description& description,
                  SRemotePolicy policy, SRemoteLimits limits, std::stop_token stop)
        {
            const auto expected = MakeNegotiation(server ? peer : local, server ? local : peer,
                                                  description, limits.Requests);
            std::vector<std::byte> storage;
            const auto send = [&](EMessage kind) -> TResult<void>
            {
                const auto sent = Send(channel, kind, expected, limits.Deadline, stop);
                if (sent.Stop != execution::ETransferStop::Completed)
                    return std::unexpected(TransferError(sent));
                return {};
            };
            const auto receive = [&](EMessage kind) -> TResult<void>
            {
                const auto message = Receive(channel, storage, limits.Deadline, stop);
                if (!message)
                    return std::unexpected(message.error());
                if (message->Kind != kind ||
                    !std::equal(expected.begin(), expected.end(), message->Bytes.begin(),
                                message->Bytes.end()))
                    return Refuse(std::errc::permission_denied);
                return {};
            };

            if (server)
            {
                if (const auto hello = receive(EMessage::Hello); !hello)
                    return hello;
                if (!Allowed(policy, local, peer, description, EPhase::Authenticated))
                    return Refuse(std::errc::permission_denied);
                if (const auto challenge = send(EMessage::Challenge); !challenge)
                    return challenge;
                return receive(EMessage::Finish);
            }
            if (const auto hello = send(EMessage::Hello); !hello)
                return hello;
            if (const auto challenge = receive(EMessage::Challenge); !challenge)
                return challenge;
            if (!Allowed(policy, local, peer, description, EPhase::Authenticated))
                return Refuse(std::errc::permission_denied);
            return send(EMessage::Finish);
        }
    } // namespace detail

    // Immovable, one caller operation at a time; no service, worker or hidden retry.
    // Quiesce before destruction. Policy callback contexts are never retained.
    class RemoteSession final
    {
    public:
        RemoteSession(const RemoteSession&) = delete;
        RemoteSession& operator=(const RemoteSession&) = delete;
        RemoteSession(RemoteSession&&) = delete;
        RemoteSession& operator=(RemoteSession&&) = delete;

        [[nodiscard]] static TResult<std::unique_ptr<RemoteSession>>
        Open(std::unique_ptr<RemoteEndpoint> endpoint, SRemoteIdentity local, SRemoteIdentity peer,
             const wire::SDescriptionView& selected, SRemotePolicy policy, SRemoteLimits limits,
             std::stop_token stop = {})
        {
            if (!endpoint || !endpoint->HasValue() || !detail::ValidLimits(limits) ||
                limits.Deadline > endpoint->Deadline() || !detail::Distinct(local, peer) ||
                selected.Profile != wire::EProfile::ProtectedScalar)
                return detail::Refuse(std::errc::invalid_argument);
            if (local.Certificate != endpoint->LocalPin() ||
                peer.Certificate != endpoint->PeerPin())
                return detail::Refuse(std::errc::permission_denied);
            const bool server = endpoint->IsServer();
            detail::Description description{};
            if (!wire::EncodeDescription(selected, description) ||
                !detail::Allowed(policy, local, peer, description, EPhase::Initial))
                return detail::Refuse(std::errc::permission_denied);
            if (const auto interrupted = detail::Interrupted(limits.Deadline, stop); interrupted)
                return std::unexpected(interrupted);
            try
            {
                auto session = std::unique_ptr<RemoteSession>{new RemoteSession{
                    std::move(endpoint), local, peer, server, description, limits}};
                if (const auto authenticated = detail::Negotiate(
                        session->Channel_, local, peer, server, description, policy, limits, stop);
                    !authenticated)
                    return std::unexpected(authenticated.error());
                session->Active_.store(true, std::memory_order_release);
                return session;
            }
            catch (const std::bad_alloc&)
            {
                return detail::Refuse(std::errc::not_enough_memory);
            }
        }

        [[nodiscard]] bool IsActive() const noexcept
        {
            return Active_.load(std::memory_order_acquire);
        }

        [[nodiscard]] TResult<void> Close() noexcept
        {
            if (Busy_.exchange(true, std::memory_order_acq_rel))
                return detail::Refuse(std::errc::device_or_resource_busy);
            Invalidate();
            Busy_.store(false, std::memory_order_release);
            return {};
        }

        [[nodiscard]] std::expected<std::uint64_t, SRemoteFailure>
        Invoke(const contributions::ContributionBinding& binding, std::uint64_t input,
               SRemotePolicy policy, std::stop_token stop = {})
        {
            using enum EOutcome;
            if (Busy_.exchange(true, std::memory_order_acq_rel))
                return Failure(NotDispatched,
                               std::make_error_code(std::errc::device_or_resource_busy));
            const SRelease release{Busy_};
            bool dispatched = false;
            try
            {
                if (Server_ || !IsActive() || Requests_ >= Limits_.Requests ||
                    !detail::Matches(Description_, binding) ||
                    !detail::Allowed(policy, Local_, Peer_, Description_, EPhase::Invocation))
                    return Failure(NotDispatched,
                                   std::make_error_code(std::errc::permission_denied));
                const auto requested = binding.RequestedContract();
                const auto& signature = requested.Signature();
                const auto arg = detail::Argument(*signature.FindInput("input"), input);
                if (!arg)
                    return Failure(NotDispatched, arg.error());
                const std::array inputs{*arg};
                if (const auto valid = requested.ValidateBefore(inputs); !valid)
                    return Failure(NotDispatched, valid.error());
                std::array<std::byte, 16> payload{};
                const auto id = static_cast<std::uint64_t>(++Requests_);
                boundary::detail::WriteUnsigned(std::span{payload}.first(8), id);
                boundary::detail::WriteUnsigned(std::span{payload}.last(8), input);
                const auto sent = detail::Send(Channel_, detail::EMessage::Invoke, payload,
                                               Limits_.Deadline, stop);
                if (sent.Stop != execution::ETransferStop::Completed)
                    return Fail(sent.ProgressKnown && sent.Transferred == 0 ? NotDispatched
                                                                            : Indeterminate,
                                detail::TransferError(sent));
                dispatched = true;
                const auto reply = detail::Receive(Channel_, Incoming_, Limits_.Deadline, stop);
                if (!reply)
                    return Fail(Indeterminate, reply.error());
                if (reply->Bytes.size() < 8 ||
                    boundary::detail::ReadUnsigned(reply->Bytes.first(8)) != id)
                    return Fail(Indeterminate, std::make_error_code(std::errc::protocol_error));
                if (reply->Kind == detail::EMessage::Refused)
                    return Fail(NotDispatched, std::make_error_code(std::errc::permission_denied));
                if (reply->Kind == detail::EMessage::Uncertain)
                    return Fail(Indeterminate,
                                std::make_error_code(std::errc::state_not_recoverable));
                if (reply->Kind != detail::EMessage::Result)
                    return Fail(Indeterminate, std::make_error_code(std::errc::protocol_error));
                const auto output = boundary::detail::ReadUnsigned(reply->Bytes.last(8));
                const auto argOut = detail::Argument(*signature.FindOutput("output"), output);
                if (!argOut)
                    return Fail(Indeterminate, argOut.error());
                const std::array outputs{*argOut};
                if (const auto valid = requested.ValidateAfter(inputs, outputs); !valid)
                    return Fail(Indeterminate, valid.error());
                return output;
            }
            catch (const std::bad_alloc&)
            {
                return Fail(dispatched ? Indeterminate : NotDispatched,
                            std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return Fail(dispatched ? Indeterminate : NotDispatched,
                            std::make_error_code(std::errc::state_not_recoverable));
            }
        }

        // All authority, endpoint bindings and grant lifetimes belong to the executing instance.
        // A wire identity or successful authentication never creates a grant.
        [[nodiscard]] std::expected<SRemoteServeReceipt, SRemoteFailure>
        ServeOne(const contributions::ContributionBinding& binding,
                 const invocation::ProtectedInvocationEndpoint& endpoint,
                 authority::AuthorityScopeView scope,
                 invocation::SProtectedInvocationPolicy localPolicy, SRemotePolicy policy,
                 std::stop_token stop = {})
        {
            using enum EOutcome;
            if (Busy_.exchange(true, std::memory_order_acq_rel))
                return Failure(NotDispatched,
                               std::make_error_code(std::errc::device_or_resource_busy));
            const SRelease release{Busy_};
            bool entered = false;
            try
            {
                if (!Server_ || !IsActive() || Requests_ >= Limits_.Requests ||
                    !detail::Matches(Description_, binding))
                    return Fail(NotDispatched, std::make_error_code(std::errc::permission_denied));
                const auto request = detail::Receive(Channel_, Incoming_, Limits_.Deadline, stop);
                if (!request)
                    return Fail(NotDispatched, request.error());
                const auto id = static_cast<std::uint64_t>(Requests_) + 1;
                if (request->Kind != detail::EMessage::Invoke ||
                    boundary::detail::ReadUnsigned(request->Bytes.first(8)) != id)
                    return Fail(NotDispatched, std::make_error_code(std::errc::protocol_error));
                ++Requests_;
                const auto input = boundary::detail::ReadUnsigned(request->Bytes.last(8));
                std::array<std::byte, 16> reply{};
                boundary::detail::WriteUnsigned(std::span{reply}.first(8), id);
                auto kind = detail::EMessage::Refused;
                EOutcome outcome = NotDispatched;
                if (detail::Allowed(policy, Local_, Peer_, Description_, EPhase::Invocation) &&
                    !detail::Interrupted(Limits_.Deadline, stop))
                {
                    const auto requested = binding.RequestedContract();
                    const auto arg =
                        detail::Argument(*requested.Signature().FindInput("input"), input);
                    if (arg)
                    {
                        const std::array inputs{*arg};
                        entered = true;
                        const auto result = invocation::InvokeProtected(binding, endpoint, inputs,
                                                                        scope, localPolicy);
                        if (result)
                        {
                            const auto* output = result->Find("output");
                            const auto* value =
                                output ? output->Value.NativeView().TryGet<std::uint64_t>()
                                       : nullptr;
                            if (value)
                            {
                                boundary::detail::WriteUnsigned(std::span{reply}.last(8), *value);
                                kind = detail::EMessage::Result;
                                outcome = ConfirmedSuccess;
                            }
                            else
                            {
                                kind = detail::EMessage::Uncertain;
                                outcome = Indeterminate;
                            }
                        }
                        else if (result.error().BehaviorCalled())
                        {
                            kind = detail::EMessage::Uncertain;
                            outcome = Indeterminate;
                        }
                        else
                            entered = false;
                    }
                }
                const auto sent =
                    detail::Send(Channel_, kind, std::span{reply}.first(detail::PayloadSize(kind)),
                                 Limits_.Deadline, stop);
                if (sent.Stop != execution::ETransferStop::Completed)
                    return Fail(entered ? Indeterminate : NotDispatched,
                                detail::TransferError(sent));
                if (outcome != ConfirmedSuccess)
                    Invalidate();
                return SRemoteServeReceipt{id, outcome};
            }
            catch (const std::bad_alloc&)
            {
                return Fail(entered ? Indeterminate : NotDispatched,
                            std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return Fail(entered ? Indeterminate : NotDispatched,
                            std::make_error_code(std::errc::state_not_recoverable));
            }
        }

    private:
        struct SRelease
        {
            std::atomic_bool& Busy;
            ~SRelease()
            {
                Busy.store(false, std::memory_order_release);
            }
        };

        RemoteSession(std::unique_ptr<RemoteEndpoint> endpoint, SRemoteIdentity local,
                      SRemoteIdentity peer, bool server, detail::Description description,
                      SRemoteLimits limits) noexcept
            : Channel_(std::move(endpoint), detail::BodyLimit), Local_(local), Peer_(peer),
              Server_(server), Description_(description), Limits_(limits)
        {
        }

        void Invalidate() noexcept
        {
            Active_.store(false, std::memory_order_release);
            Channel_.Close();
        }

        [[nodiscard]] static std::unexpected<SRemoteFailure> Failure(EOutcome outcome,
                                                                     std::error_code error) noexcept
        {
            return std::unexpected(SRemoteFailure{outcome, error});
        }

        [[nodiscard]] std::unexpected<SRemoteFailure> Fail(EOutcome outcome,
                                                           std::error_code error) noexcept
        {
            Invalidate();
            return Failure(outcome, error);
        }

        detail::RemoteFramedEndpoint Channel_;
        const SRemoteIdentity Local_;
        const SRemoteIdentity Peer_;
        const bool Server_;
        const detail::Description Description_;
        const SRemoteLimits Limits_;
        std::vector<std::byte> Incoming_;
        std::uint32_t Requests_ = 0;
        std::atomic_bool Active_{false};
        std::atomic_bool Busy_{false};
    };

#endif
} // namespace ue::instance::remote
