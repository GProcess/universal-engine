#pragma once

#include <ue/boundary/FramedEndpoint.hpp>
#include <ue/instance/LocalInstance.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>
#include <ue/process/ExternalProtocol.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>

namespace ue::instance
{
    namespace wire = process::interaction;

    inline constexpr SVersion LocalProfileV1{1, 0, 0};
    inline constexpr std::uint32_t MaximumRequests = 64;
    inline constexpr auto MaximumSessionDuration = std::chrono::seconds{60};

    enum class EPhase
    {
        Initial,
        Authenticated,
        Invocation
    };

    using LocalAuthorize = bool (*)(const SInstance&, const SInstance&,
                                    const wire::SDescriptionView&, EPhase, void*) noexcept;

    struct SLocalPolicy
    {
        LocalAuthorize Authorize = nullptr;
        void* Context = nullptr;
    };

    struct SLocalLimits
    {
        std::uint32_t Requests = 0;
        execution::Deadline Deadline{};
    };

    enum class EOutcome
    {
        NotDispatched,
        ConfirmedSuccess,
        Indeterminate
    };

    struct SLocalFailure
    {
        EOutcome Outcome;
        std::error_code Error;
    };

    struct SServeReceipt
    {
        std::uint64_t Request;
        EOutcome Outcome;
    };

    namespace detail
    {
        inline constexpr std::size_t BodyLimit = 1024;
        inline constexpr std::string_view Protocol = "ue.instance.local";
        using Description = std::array<std::byte, wire::DescriptionSize>;

        enum class EMessage : std::uint8_t
        {
            Hello = 1,
            Challenge = 2,
            Proof = 3,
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
            case EMessage::Proof:
            case EMessage::Finish:
                return 32;
            case EMessage::Challenge:
                return 64;
            case EMessage::Invoke:
            case EMessage::Result:
                return 16;
            case EMessage::Refused:
            case EMessage::Uncertain:
                return 8;
            }
            return 0;
        }

        [[nodiscard]] inline std::error_code Interrupted(execution::Deadline deadline,
                                                         std::stop_token stop) noexcept
        {
            if (stop.stop_requested())
                return std::make_error_code(std::errc::operation_canceled);
            if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
                return std::make_error_code(std::errc::timed_out);
            return {};
        }

        [[nodiscard]] inline bool ValidLimits(SLocalLimits limits) noexcept
        {
            const auto now = execution::MonotonicClock::now();
            const auto upper = execution::MakeDeadline(
                now,
                std::chrono::duration_cast<execution::MonotonicDuration>(MaximumSessionDuration));
            return limits.Requests && limits.Requests <= MaximumRequests && upper &&
                   limits.Deadline > now && limits.Deadline <= *upper;
        }

        [[nodiscard]] inline std::error_code
        TransferError(const boundary::SLocalTransferProgress& progress) noexcept
        {
            return progress.Error ? progress.Error
                                  : std::make_error_code(std::errc::connection_reset);
        }

        [[nodiscard]] inline boundary::SLocalTransferProgress
        Send(boundary::FramedEndpoint& channel, EMessage kind, std::span<const std::byte> bytes,
             execution::Deadline deadline, std::stop_token stop) noexcept
        {
            if (const auto interrupted = Interrupted(deadline, stop); interrupted)
                return boundary::detail::Failed(interrupted);
            if (!PayloadSize(kind) || bytes.size() != PayloadSize(kind))
                return boundary::detail::Failed(std::make_error_code(std::errc::protocol_error));
            std::array<std::byte, 65> payload{};
            payload[0] = static_cast<std::byte>(kind);
            std::copy(bytes.begin(), bytes.end(), payload.begin() + 1);
            std::array<std::byte, boundary::FrameHeaderSize + BodyLimit> frame{};
            const auto encoded = boundary::EncodeFrame({Protocol,
                                                        boundary::BytesRepresentation,
                                                        LocalProfileV1,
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

        [[nodiscard]] inline TResult<SMessage> Receive(boundary::FramedEndpoint& channel,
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

        inline void WriteInstance(std::span<std::byte> output, const SInstance& instance) noexcept
        {
            std::copy(instance.Logical.begin(), instance.Logical.end(), output.begin());
            std::copy(instance.Incarnation.begin(), instance.Incarnation.end(),
                      output.begin() + 32);
            boundary::detail::WriteUnsigned(output.subspan(64, 8), instance.Process);
        }

        using Transcript = std::array<std::byte, 32 + 144 + 64 + wire::DescriptionSize + 4 + 1>;

        [[nodiscard]] inline Transcript
        MakeTranscript(const SInstance& client, const SInstance& server,
                       const Identity& clientNonce, const Identity& serverNonce,
                       const Description& description, std::uint32_t requests) noexcept
        {
            Transcript result{};
            constexpr std::string_view domain = "ue.instance.local/1.0.0";
            const auto label = std::as_bytes(std::span{domain.data(), domain.size()});
            std::copy(label.begin(), label.end(), result.begin());
            WriteInstance(std::span{result}.subspan(32, 72), client);
            WriteInstance(std::span{result}.subspan(104, 72), server);
            std::copy(clientNonce.begin(), clientNonce.end(), result.begin() + 176);
            std::copy(serverNonce.begin(), serverNonce.end(), result.begin() + 208);
            std::copy(description.begin(), description.end(), result.begin() + 240);
            boundary::detail::WriteUnsigned(std::span{result}.subspan(240 + description.size(), 4),
                                            requests);
            return result;
        }

        [[nodiscard]] inline TResult<Identity> Proof(const PairwiseSecret& key,
                                                     Transcript& transcript, EMessage kind) noexcept
        {
            transcript.back() = static_cast<std::byte>(kind);
            return Mac(key, transcript);
        }

        [[nodiscard]] inline bool Allowed(SLocalPolicy policy, const SInstance& local,
                                          const SInstance& peer, const Description& description,
                                          EPhase phase) noexcept
        {
            const auto decoded = wire::DecodeDescription(description);
            return decoded && policy.Authorize &&
                   policy.Authorize(local, peer, *decoded, phase, policy.Context);
        }

        [[nodiscard]] inline TResult<void>
        Authenticate(boundary::FramedEndpoint& channel, const SInstance& local,
                     const SInstance& peer, bool server, const Description& description,
                     const PairwiseSecret& key, SLocalPolicy policy, SLocalLimits limits,
                     std::stop_token stop)
        {
            const auto nonce = RandomIdentity();
            if (!nonce)
                return std::unexpected(nonce.error());
            std::vector<std::byte> storage;
            const auto send = [&](EMessage kind, std::span<const std::byte> bytes) -> TResult<void>
            {
                const auto sent = Send(channel, kind, bytes, limits.Deadline, stop);
                if (sent.Stop != execution::ETransferStop::Completed)
                    return std::unexpected(TransferError(sent));
                return {};
            };
            const auto receive = [&] { return Receive(channel, storage, limits.Deadline, stop); };
            Identity other{};
            if (server)
            {
                const auto hello = receive();
                if (!hello)
                    return std::unexpected(hello.error());
                if (hello->Kind != EMessage::Hello)
                    return Refuse(std::errc::protocol_error);
                std::copy(hello->Bytes.begin(), hello->Bytes.end(), other.begin());
                if (!Nonzero(other) || other == *nonce)
                    return Refuse();
                auto transcript =
                    MakeTranscript(peer, local, other, *nonce, description, limits.Requests);
                const auto proof = Proof(key, transcript, EMessage::Challenge);
                if (!proof)
                    return std::unexpected(proof.error());
                std::array<std::byte, 64> challenge{};
                std::copy(nonce->begin(), nonce->end(), challenge.begin());
                std::copy(proof->begin(), proof->end(), challenge.begin() + 32);
                if (const auto sent = send(EMessage::Challenge, challenge); !sent)
                    return sent;
                const auto reply = receive();
                if (!reply)
                    return std::unexpected(reply.error());
                const auto expected = Proof(key, transcript, EMessage::Proof);
                if (!expected)
                    return std::unexpected(expected.error());
                if (reply->Kind != EMessage::Proof || !EqualMac(*expected, reply->Bytes) ||
                    !Allowed(policy, local, peer, description, EPhase::Authenticated))
                    return Refuse();
                const auto finish = Proof(key, transcript, EMessage::Finish);
                if (!finish)
                    return std::unexpected(finish.error());
                return send(EMessage::Finish, *finish);
            }
            if (const auto sent = send(EMessage::Hello, *nonce); !sent)
                return sent;
            const auto challenge = receive();
            if (!challenge)
                return std::unexpected(challenge.error());
            if (challenge->Kind != EMessage::Challenge)
                return Refuse(std::errc::protocol_error);
            std::copy_n(challenge->Bytes.begin(), other.size(), other.begin());
            if (!Nonzero(other) || other == *nonce)
                return Refuse();
            auto transcript =
                MakeTranscript(local, peer, *nonce, other, description, limits.Requests);
            const auto expected = Proof(key, transcript, EMessage::Challenge);
            if (!expected)
                return std::unexpected(expected.error());
            if (!EqualMac(*expected, challenge->Bytes.last(32)) ||
                !Allowed(policy, local, peer, description, EPhase::Authenticated))
                return Refuse();
            const auto proof = Proof(key, transcript, EMessage::Proof);
            if (!proof)
                return std::unexpected(proof.error());
            if (const auto sent = send(EMessage::Proof, *proof); !sent)
                return sent;
            const auto finish = receive();
            if (!finish)
                return std::unexpected(finish.error());
            const auto finalProof = Proof(key, transcript, EMessage::Finish);
            if (!finalProof)
                return std::unexpected(finalProof.error());
            if (finish->Kind != EMessage::Finish || !EqualMac(*finalProof, finish->Bytes))
                return Refuse();
            return {};
        }

        [[nodiscard]] inline bool
        Matches(const Description& description,
                const contributions::ContributionBinding& binding) noexcept
        {
            if (!binding.CheckAssociations())
                return false;
            const auto requested = binding.RequestedContract();
            const auto contribution = binding.Contribution();
            const auto offered = contribution.Contract();
            if (!offered)
                return false;
            const auto& signature = requested.Signature();
            const auto& descriptorContract = signature.Descriptor();
            const auto& offeredContract = offered->Signature().Descriptor();
            const auto& descriptor = contribution.Descriptor();
            Description canonical{};
            const wire::SDescriptionView view{
                wire::EProfile::ProtectedScalar, descriptor.Version(),
                descriptorContract.Version(),    descriptor.Id().Text(),
                descriptor.Kind().Text(),        descriptorContract.Id().Text()};
            if (!wire::EncodeDescription(view, canonical) || canonical != description ||
                offeredContract.Id() != descriptorContract.Id() ||
                !information::VersionsEqual(offeredContract.Version(),
                                            descriptorContract.Version()))
                return false;
            const auto* declarations = requested.Declarations();
            if (!declarations ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
                return false;
            std::size_t effects = 0;
            std::size_t authorities = 0;
            for (const auto& property : declarations->Properties())
            {
                effects += property.Kind() == contract::EContractPropertyKind::Effect ? 1U : 0U;
                authorities +=
                    property.Kind() == contract::EContractPropertyKind::AuthorityRequirement ? 1U
                                                                                             : 0U;
            }
            if (effects != 1 || !authorities)
                return false;
            const auto* input = signature.FindInput("input");
            const auto* output = signature.FindOutput("output");
            return signature.Inputs().size() == 1 && signature.Outputs().size() == 1 && input &&
                   output && input->IsRequired() && output->IsRequired() &&
                   input->Representation() && output->Representation() &&
                   input->Representation()->NativeType() &&
                   output->Representation()->NativeType() &&
                   *input->Representation()->NativeType() == typeid(std::uint64_t) &&
                   *output->Representation()->NativeType() == typeid(std::uint64_t);
        }

        [[nodiscard]] inline TResult<contract::SNamedArgument>
        Argument(const contract::InformationRequirement& requirement, const std::uint64_t& value)
        {
            const auto view = information::SemanticValueView::Bind(
                *requirement.Representation(), information::ValueView::Borrow(value));
            if (!view)
                return std::unexpected(view.error());
            return contract::SNamedArgument{requirement.Name(), *view};
        }
    } // namespace detail

    // Immovable, one caller operation at a time; no service, worker or hidden retry.
    // Quiesce before destruction. Trust keys and callback contexts are never retained.
    class LocalSession final
    {
    public:
        LocalSession(const LocalSession&) = delete;
        LocalSession& operator=(const LocalSession&) = delete;
        LocalSession(LocalSession&&) = delete;
        LocalSession& operator=(LocalSession&&) = delete;

        [[nodiscard]] static TResult<std::unique_ptr<LocalSession>>
        Open(boundary::LocalEndpoint endpoint, SInstance local, SInstance peer, bool server,
             const wire::SDescriptionView& selected, const PairwiseSecret& key, SLocalPolicy policy,
             SLocalLimits limits, std::stop_token stop = {})
        {
            if (!endpoint.HasValue() || !detail::ValidLimits(limits) || !detail::Nonzero(key) ||
                selected.Profile != wire::EProfile::ProtectedScalar)
                return detail::Refuse(std::errc::invalid_argument);
            if (const auto checked = detail::CheckNative(endpoint.Native(), local, peer, server);
                !checked)
                return std::unexpected(checked.error());
            detail::Description description{};
            if (!wire::EncodeDescription(selected, description) ||
                !detail::Allowed(policy, local, peer, description, EPhase::Initial))
                return detail::Refuse();
            if (const auto interrupted = detail::Interrupted(limits.Deadline, stop); interrupted)
                return std::unexpected(interrupted);
            try
            {
                auto session = std::unique_ptr<LocalSession>{new LocalSession{
                    std::move(endpoint), local, peer, server, description, limits}};
                if (const auto authenticated =
                        detail::Authenticate(session->Channel_, local, peer, server, description,
                                             key, policy, limits, stop);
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

        [[nodiscard]] std::expected<std::uint64_t, SLocalFailure>
        Invoke(const contributions::ContributionBinding& binding, std::uint64_t input,
               SLocalPolicy policy, std::stop_token stop = {})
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
        [[nodiscard]] std::expected<SServeReceipt, SLocalFailure>
        ServeOne(const contributions::ContributionBinding& binding,
                 const invocation::ProtectedInvocationEndpoint& endpoint,
                 authority::AuthorityScopeView scope,
                 invocation::SProtectedInvocationPolicy localPolicy, SLocalPolicy policy,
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
                return SServeReceipt{id, outcome};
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

        LocalSession(boundary::LocalEndpoint endpoint, SInstance local, SInstance peer, bool server,
                     detail::Description description, SLocalLimits limits) noexcept
            : Channel_(std::move(endpoint), detail::BodyLimit), Local_(local), Peer_(peer),
              Server_(server), Description_(description), Limits_(limits)
        {
        }

        void Invalidate() noexcept
        {
            Active_.store(false, std::memory_order_release);
            Channel_.Close();
        }

        [[nodiscard]] static std::unexpected<SLocalFailure> Failure(EOutcome outcome,
                                                                    std::error_code error) noexcept
        {
            return std::unexpected(SLocalFailure{outcome, error});
        }

        [[nodiscard]] std::unexpected<SLocalFailure> Fail(EOutcome outcome,
                                                          std::error_code error) noexcept
        {
            Invalidate();
            return Failure(outcome, error);
        }

        boundary::FramedEndpoint Channel_;
        const SInstance Local_;
        const SInstance Peer_;
        const bool Server_;
        const detail::Description Description_;
        const SLocalLimits Limits_;
        std::vector<std::byte> Incoming_;
        std::uint32_t Requests_ = 0;
        std::atomic_bool Active_{false};
        std::atomic_bool Busy_{false};
    };
} // namespace ue::instance
