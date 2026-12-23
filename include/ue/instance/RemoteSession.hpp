#pragma once

#include <ue/instance/RemoteEndpoint.hpp>
#include <ue/instance/LocalSession.hpp>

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
        using boundary::SLocalTransferProgress;
        using boundary::FrameHeaderSize;
        using boundary::DefaultBodyLimit;
        using boundary::DecodeFrame;
        using boundary::InspectHeader;
        using ue::instance::detail::Matches;
        using ue::instance::detail::Argument;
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
                const auto valid = DecodeFrame(encoded, Limit_);
                if (!valid)
                    return boundary::detail::Failed(valid.error());
                auto result = WriteAll(encoded, token, deadline);
                if (result.Stop != execution::ETransferStop::Completed &&
                    (!result.ProgressKnown || result.Transferred != 0 ||
                     result.Stop == execution::ETransferStop::Failed ||
                     result.Stop == execution::ETransferStop::EndOfStream))
                    Failed_.store(true, std::memory_order_release);
                return result;
            }

            // The vector is empty on refusal/interruption. A complete structural
            // frame is returned, not an implicitly interpreted business value.
            [[nodiscard]] SLocalTransferProgress
            Receive(std::vector<std::byte>& output, std::stop_token token = {},
                    execution::OptionalDeadline deadline = std::nullopt)
            {
                using execution::ETransferStop;
                output.clear();
                if (!HasValue())
                    return boundary::detail::Failed(std::make_error_code(std::errc::not_connected));
                std::array<std::byte, FrameHeaderSize> header{};
                auto received = ReadAll(header, token, deadline);
                if (received.Stop != ETransferStop::Completed)
                {
                    if (!received.ProgressKnown || received.Transferred ||
                        received.Stop == ETransferStop::Failed)
                        Poison(received);
                    return received;
                }
                const auto size = InspectHeader(header, Limit_);
                if (!size)
                {
                    received.Stop = ETransferStop::Failed;
                    received.Error = size.error();
                    Poison(received);
                    return received;
                }
                try
                {
                    output.resize(FrameHeaderSize + *size);
                }
                catch (const std::bad_alloc&)
                {
                    received.Stop = ETransferStop::Failed;
                    received.Error = std::make_error_code(std::errc::not_enough_memory);
                    Poison(received);
                    return received;
                }
                std::copy(header.begin(), header.end(), output.begin());
                auto body = ReadAll(std::span{output}.subspan(FrameHeaderSize), token, deadline);
                body.Transferred += FrameHeaderSize;
                if (body.Stop == ETransferStop::Completed)
                {
                    const auto valid = DecodeFrame(output, Limit_);
                    if (valid)
                        return body;
                    body.Stop = ETransferStop::Failed;
                    body.Error = valid.error();
                }
                output.clear();
                Poison(body);
                return body;
            }

        private:
            void Poison(SLocalTransferProgress& progress) noexcept
            {
                if (progress.Stop == execution::ETransferStop::EndOfStream)
                {
                    progress.Stop = execution::ETransferStop::Failed;
                    progress.Error = std::make_error_code(std::errc::protocol_error);
                }
                Failed_.store(true, std::memory_order_release);
            }

            [[nodiscard]] SLocalTransferProgress ReadAll(std::span<std::byte> output,
                                                         std::stop_token token,
                                                         execution::OptionalDeadline deadline) noexcept
            {
                std::size_t count = 0;
                while (count < output.size())
                {
                    auto result = Endpoint_->Read(output.subspan(count), token, deadline);
                    count += result.Transferred;
                    if (result.Stop != execution::ETransferStop::Completed)
                        return {count, result.Stop, result.Error, result.ProgressKnown};
                    if (result.Transferred == 0)
                        return {count, execution::ETransferStop::Failed,
                                std::make_error_code(std::errc::io_error)};
                }
                return {count, execution::ETransferStop::Completed, {}};
            }

            [[nodiscard]] SLocalTransferProgress WriteAll(std::span<const std::byte> input,
                                                          std::stop_token token,
                                                          execution::OptionalDeadline deadline) noexcept
            {
                std::size_t count = 0;
                while (count < input.size())
                {
                    auto result = Endpoint_->Write(input.subspan(count), token, deadline);
                    count += result.Transferred;
                    if (result.Stop != execution::ETransferStop::Completed)
                        return {count, result.Stop, result.Error, result.ProgressKnown};
                    if (result.Transferred == 0)
                        return {count, execution::ETransferStop::Failed,
                                std::make_error_code(std::errc::io_error)};
                }
                return {count, execution::ETransferStop::Completed, {}};
            }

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
            if (!PayloadSize(kind) || bytes.size() != PayloadSize(kind))
                return boundary::detail::Failed(std::make_error_code(std::errc::protocol_error));
            std::array<std::byte, NegotiationSize + 1> payload{};
            payload[0] = static_cast<std::byte>(kind);
            std::copy(bytes.begin(), bytes.end(), payload.begin() + 1);
            std::array<std::byte, boundary::FrameHeaderSize + BodyLimit> frame{};
            const auto encoded = boundary::EncodeFrame({Protocol,
                                                        boundary::BytesRepresentation,
                                                        RemoteProfileV1,
                                                        {1, 0, 0},
                                                        std::span{payload}.first(bytes.size() + 1)},
                                                       frame, BodyLimit);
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
            const auto frame = boundary::DecodeFrame(storage, BodyLimit);
            if (!frame || frame->SemanticId != Protocol ||
                frame->RepresentationId != boundary::BytesRepresentation ||
                !boundary::detail::VersionOne(frame->SemanticVersion) ||
                !boundary::detail::VersionOne(frame->RepresentationVersion) ||
                frame->Payload.empty())
                return Refuse(std::errc::protocol_error);
            const auto kind =
                static_cast<EMessage>(std::to_integer<std::uint8_t>(frame->Payload[0]));
            if (!PayloadSize(kind) || frame->Payload.size() != 1 + PayloadSize(kind))
                return Refuse(std::errc::protocol_error);
            return SMessage{kind, frame->Payload.subspan(1)};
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
        Open(std::unique_ptr<RemoteEndpoint> endpoint, SRemoteIdentity local,
             SRemoteIdentity peer, const wire::SDescriptionView& selected, SRemotePolicy policy,
             SRemoteLimits limits, std::stop_token stop = {})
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
                if (const auto authenticated =
                        detail::Negotiate(session->Channel_, local, peer, server, description,
                                          policy, limits, stop);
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

        RemoteSession(std::unique_ptr<RemoteEndpoint> endpoint, SRemoteIdentity local, SRemoteIdentity peer, bool server,
                     detail::Description description, SRemoteLimits limits) noexcept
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
