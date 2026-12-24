#pragma once

#include <ue/execution/ByteStream.hpp>
#include <ue/execution/Temporal.hpp>
#include <ue/extension/ExtensionPoints.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <vector>

namespace ue::extension
{
    using InteractionBytes = std::vector<std::byte>;
    inline constexpr std::string_view InteractionContractIdentity = "ue.interaction.framed";
    inline constexpr SVersion InteractionVersion{1, 0, 0};
    inline constexpr std::size_t InteractionHeaderBytes = 14;
    inline constexpr std::size_t MaxInteractionPayload = 65536;

    enum class EFrameDirection : unsigned char
    {
        Request = 1,
        Reply = 2
    };

    enum class EFrameOperation
    {
        Encode,
        Decode
    };

    // Borrowed only for one synchronous codec invocation. The span is
    // never serialized and must not escape the callback.
    struct SFrameRequest
    {
        EFrameOperation Operation;
        EFrameDirection Direction;
        std::uint64_t Correlation;
        std::span<const std::byte> Bytes;
    };

    struct SInteractionControl
    {
        std::stop_token Stop;
        execution::OptionalDeadline Deadline;
    };

    struct SInteractionLimits
    {
        std::size_t PayloadBytes;
        std::size_t BufferBytes;
        std::size_t Exchanges;
        bool RequireIsolation = false;
    };

    enum class EInteractionRole
    {
        Codec,
        Initiator,
        Responder
    };

    enum class EInteractionProfile
    {
        Unsupported,
        TrustedPureNative
    };

    enum class EInteractionPhase
    {
        Selection,
        Admission,
        Initiator,
        EncodeRequest,
        TransferRequest,
        DecodeRequest,
        Responder,
        EncodeReply,
        TransferReply,
        DecodeReply,
        Validation,
        Exception
    };

    struct SFrameProgress
    {
        std::size_t Accepted = 0;
        std::size_t Received = 0;
        std::size_t Backpressure = 0;
        bool Closed = false;
        bool EndOfStream = false;
    };

    struct SInteractionFacts
    {
        SFrameProgress Request;
        SFrameProgress Reply;
        bool InitiatorMayHaveRun = false;
        bool ResponderMayHaveRun = false;
        std::size_t CodecCalls = 0;
    };

    // Trusted host evidence establishes current admission and applicable
    // leases, independently of claimed contribution origin. Callbacks and
    // all definitions must remain stable through result destruction.
    using InteractionAuthorization = bool (*)(EInteractionRole,
                                              const contributions::ContributionBinding&,
                                              const invocation::InvocationEndpoint&, std::uint64_t,
                                              void*) noexcept;
    using InteractionProgressObserver = void (*)(EFrameDirection, const SFrameProgress&,
                                                 void*) noexcept;

    struct SInteractionPolicies
    {
        PointAdmissionOperation Point = nullptr;
        invocation::SInvocationPolicy Codec;
        invocation::SInvocationPolicy Initiator;
        invocation::SInvocationPolicy Responder;
        InteractionAuthorization Authorize = nullptr;
        InteractionProgressObserver Observe = nullptr;
        void* Context = nullptr;
        EInteractionProfile Profile = EInteractionProfile::Unsupported;
    };

    struct SInteractionParticipant
    {
        const contributions::ContributionBinding& Binding;
        const invocation::InvocationEndpoint& Endpoint;
    };

    struct SInteractionFailure
    {
        EInteractionPhase Phase;
        std::error_code Error;
        SInteractionFacts Facts;
        std::optional<invocation::SInvocationFailure> Invocation;
        std::exception_ptr Exception;
    };

    struct SInteractionSuccess
    {
        InteractionBytes Reply;
        SInteractionFacts Facts;
    };

    using InteractionResult = std::expected<SInteractionSuccess, SInteractionFailure>;

    namespace detail
    {
        [[nodiscard]] inline TResult<void>
        InteractionBoundary(const SInteractionControl& control) noexcept
        {
            if (control.Stop.stop_requested())
                return std::unexpected(std::make_error_code(std::errc::operation_canceled));
            if (execution::IsExpired(control.Deadline, execution::MonotonicClock::now()))
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            return {};
        }

        // Initial profile: version, direction, 64-bit correlation, 32-bit
        // payload length, all integers little-endian. Provider chooses the
        // payload coding; it cannot change the host's boundary identity.
        [[nodiscard]] inline bool ValidFrame(std::span<const std::byte> bytes,
                                             EFrameDirection direction, std::uint64_t correlation,
                                             std::size_t payloadSize) noexcept
        {
            if (payloadSize > MaxInteractionPayload ||
                bytes.size() != InteractionHeaderBytes + payloadSize || bytes[0] != std::byte{1} ||
                bytes[1] != static_cast<std::byte>(direction))
                return false;
            std::uint64_t id = 0;
            std::uint32_t length = 0;
            for (std::size_t i = 0; i < 8; ++i)
                id |= std::to_integer<std::uint64_t>(bytes[2 + i]) << (8 * i);
            for (std::size_t i = 0; i < 4; ++i)
                length |= std::to_integer<std::uint32_t>(bytes[10 + i]) << (8 * i);
            return id == correlation && length == payloadSize;
        }

        [[nodiscard]] inline bool PureInteractionContract(contract::ContractView view) noexcept
        {
            if (!view.CheckAssociations())
                return false;
            const auto* declarations = view.Declarations();
            if (declarations == nullptr ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
                return false;
            for (const auto& property : declarations->Properties())
            {
                if (property.Kind() == contract::EContractPropertyKind::Effect ||
                    property.Kind() == contract::EContractPropertyKind::AuthorityRequirement)
                    return false;
            }
            return true;
        }

        template <typename T>
        [[nodiscard]] bool FrameRequirement(const contract::InformationRequirement& req,
                                            std::string_view name, std::string_view semantic,
                                            std::string_view representation) noexcept
        {
            if (!req.IsRequired() || req.Name() != name || req.Representation() == nullptr)
                return false;
            const auto& rep = *req.Representation();
            const auto& descriptor = rep.Descriptor();
            return rep.NativeType() != nullptr && *rep.NativeType() == typeid(T) &&
                   descriptor.Id().Text() == representation &&
                   descriptor.SemanticId().Text() == semantic &&
                   information::VersionsEqual(descriptor.Version(), InteractionVersion) &&
                   information::VersionsEqual(descriptor.SemanticVersion(), InteractionVersion);
        }

        [[nodiscard]] inline bool PayloadProfile(contract::ContractView view) noexcept
        {
            if (!PureInteractionContract(view))
                return false;
            const auto& s = view.Signature();
            return s.Inputs().size() == 1 && s.Outputs().size() == 1 &&
                   FrameRequirement<InteractionBytes>(s.Inputs().front(), "input",
                                                      "ue.interaction.payload",
                                                      "ue.interaction.payload.native") &&
                   FrameRequirement<InteractionBytes>(s.Outputs().front(), "output",
                                                      "ue.interaction.payload",
                                                      "ue.interaction.payload.native");
        }

        [[nodiscard]] inline bool CodecProfile(contract::ContractView view) noexcept
        {
            if (!PureInteractionContract(view))
                return false;
            const auto& s = view.Signature();
            return s.Descriptor().Id().Text() == InteractionContractIdentity &&
                   information::VersionsEqual(s.Descriptor().Version(), InteractionVersion) &&
                   s.Inputs().size() == 1 && s.Outputs().size() == 1 &&
                   FrameRequirement<SFrameRequest>(s.Inputs().front(), "frame",
                                                   "ue.interaction.codec_request",
                                                   "ue.interaction.codec_request.native") &&
                   FrameRequirement<InteractionBytes>(s.Outputs().front(), "bytes",
                                                      "ue.interaction.codec_result",
                                                      "ue.interaction.codec_result.native");
        }

        [[nodiscard]] inline bool
        SameParticipant(const contributions::ContributionBinding& a,
                        const contributions::ContributionBinding& b) noexcept
        {
            const auto& left = a.Contribution().Descriptor();
            const auto& right = b.Contribution().Descriptor();
            return left.Id() == right.Id() &&
                   information::VersionsEqual(left.Version(), right.Version());
        }

        // Single-threaded bounded pump: write until backpressure, then drain
        // the admitted prefix. No implicit waiting or retry after a failure.
        // Every prefix and permanent EOF is observed on the actual FIFO.
        [[nodiscard]] inline TResult<void>
        TransferFrame(execution::ByteStream& stream, std::span<const std::byte> frame,
                      std::span<std::byte> received, EFrameDirection direction,
                      const SInteractionControl& control, SFrameProgress& progress,
                      InteractionProgressObserver observe, void* context) noexcept
        {
            const auto finish = [&](std::error_code error) -> TResult<void>
            {
                const auto closed = stream.Close();
                progress.Closed = closed.has_value();
                if (error)
                    return std::unexpected(error);
                if (!closed)
                    return std::unexpected(closed.error());
                return {};
            };
            const auto notify = [&]()
            {
                if (observe)
                    observe(direction, progress, context);
            };
            if (frame.empty() || received.size() != frame.size())
                return finish(std::make_error_code(std::errc::invalid_argument));

            while (progress.Received < frame.size())
            {
                while (progress.Accepted < frame.size())
                {
                    if (const auto boundary = InteractionBoundary(control); !boundary)
                        return finish(boundary.error());
                    const auto written = stream.TryWrite(frame.subspan(progress.Accepted));
                    if (!written)
                    {
                        if (written.error() != std::errc::no_buffer_space ||
                            progress.Accepted == progress.Received)
                            return finish(written.error());
                        ++progress.Backpressure;
                        break;
                    }
                    progress.Accepted += *written;
                    notify();
                }
                if (progress.Accepted == frame.size() && !progress.Closed)
                {
                    if (const auto closed = finish({}); !closed)
                        return closed;
                }
                while (progress.Received < progress.Accepted)
                {
                    if (const auto boundary = InteractionBoundary(control); !boundary)
                        return finish(boundary.error());
                    const auto read = stream.TryRead(
                        received.subspan(progress.Received, progress.Accepted - progress.Received));
                    if (!read || *read == 0)
                        return finish(read ? std::make_error_code(std::errc::broken_pipe)
                                           : read.error());
                    progress.Received += *read;
                    notify();
                }
            }
            if (const auto boundary = InteractionBoundary(control); !boundary)
                return finish(boundary.error());
            std::array<std::byte, 1> extra{};
            const auto eof = stream.TryRead(extra);
            if (!eof || *eof != 0)
                return finish(eof ? make_error_code(EErrorCode::InvalidState) : eof.error());
            progress.EndOfStream = true;
            return {};
        }
    } // namespace detail

    // Optional synchronous native adapter. No global bus, executable frame
    // contents, automatic routing or authority transfer. The host owns both
    // directional FIFO lifetimes and holds the exact point gate throughout.
    class ExtensionInteraction final
    {
    public:
        [[nodiscard]] static InteractionResult
        Exchange(PointCatalog& catalog, const PointHandle& point, const PointBinding& selected,
                 const invocation::InvocationEndpoint& codec, SInteractionParticipant initiator,
                 SInteractionParticipant responder, const InteractionBytes& input,
                 std::uint64_t correlation, SInteractionLimits limits,
                 SInteractionPolicies policies, SInteractionControl control = {},
                 authority::AuthorityScopeView scope = {})
        {
            using enum EInteractionPhase;
            SInteractionFacts facts{};
            const auto fail = [&](EInteractionPhase phase, std::error_code error,
                                  std::optional<invocation::SInvocationFailure> nested = {},
                                  std::exception_ptr exception = {}) -> InteractionResult
            {
                return std::unexpected(SInteractionFailure{
                    phase, error ? error : make_error_code(EErrorCode::InvalidState), facts, nested,
                    std::move(exception)});
            };

            if (limits.PayloadBytes > MaxInteractionPayload || limits.BufferBytes == 0 ||
                limits.BufferBytes > MaxInteractionPayload + InteractionHeaderBytes ||
                limits.Exchanges == 0 || input.size() > limits.PayloadBytes || correlation == 0)
                return fail(Selection, std::make_error_code(std::errc::invalid_argument));
            if (limits.RequireIsolation || !scope.empty() ||
                policies.Profile != EInteractionProfile::TrustedPureNative ||
                !initiator.Endpoint.CheckBinding(initiator.Binding) ||
                !responder.Endpoint.CheckBinding(responder.Binding) ||
                !detail::PayloadProfile(initiator.Binding.RequestedContract()) ||
                !detail::PayloadProfile(responder.Binding.RequestedContract()) ||
                detail::SameParticipant(initiator.Binding, responder.Binding))
                return fail(Selection, std::make_error_code(std::errc::operation_not_supported));
            if (policies.Point == nullptr || policies.Authorize == nullptr ||
                policies.Codec.Admit == nullptr || policies.Initiator.Admit == nullptr ||
                policies.Responder.Admit == nullptr)
                return fail(Admission, std::make_error_code(std::errc::permission_denied));
            if (const auto boundary = detail::InteractionBoundary(control); !boundary)
                return fail(Selection, boundary.error());

            EInteractionPhase current = Admission;
            try
            {
                auto selectedResult = catalog.ConsumeAt<InteractionResult>(
                    point, selected, policies.Point,
                    [&](const contributions::ContributionBinding& binding,
                        const auto& renew) -> TResult<InteractionResult>
                    {
                        if (!codec.CheckBinding(binding) ||
                            !detail::CodecProfile(binding.RequestedContract()) ||
                            detail::SameParticipant(binding, initiator.Binding) ||
                            detail::SameParticipant(binding, responder.Binding))
                            return fail(Selection,
                                        std::make_error_code(std::errc::invalid_argument));
                        const auto allowed =
                            [&](EInteractionRole role, SInteractionParticipant participant)
                        {
                            return participant.Endpoint.CheckBinding(participant.Binding) &&
                                   policies.Authorize(role, participant.Binding,
                                                      participant.Endpoint, correlation,
                                                      policies.Context);
                        };
                        const SInteractionParticipant codecParticipant{binding, codec};
                        if (!allowed(EInteractionRole::Codec, codecParticipant) ||
                            !allowed(EInteractionRole::Initiator, initiator) ||
                            !allowed(EInteractionRole::Responder, responder))
                            return fail(Admission,
                                        std::make_error_code(std::errc::permission_denied));

                        const auto check = [&](EInteractionRole role,
                                               SInteractionParticipant participant) -> TResult<void>
                        {
                            if (const auto boundary = detail::InteractionBoundary(control);
                                !boundary)
                                return boundary;
                            if (const auto renewed = renew(); !renewed)
                                return renewed;
                            if (!allowed(role, participant))
                                return std::unexpected(
                                    std::make_error_code(std::errc::permission_denied));
                            return detail::InteractionBoundary(control);
                        };

                        // Participant invocation produces an owned typed payload.
                        const auto participant =
                            [&](SInteractionParticipant target, EInteractionRole role,
                                const InteractionBytes& value, invocation::SInvocationPolicy policy,
                                bool& called)
                            -> std::expected<invocation::InvocationOutputs, SInteractionFailure>
                        {
                            if (const auto admitted = check(role, target); !admitted)
                                return std::unexpected(fail(current, admitted.error()).error());
                            const auto& req =
                                target.Binding.RequestedContract().Signature().Inputs().front();
                            const auto arg = information::SemanticValueView::Bind(
                                *req.Representation(), information::ValueView::Borrow(value));
                            if (!arg)
                                return std::unexpected(fail(current, arg.error()).error());
                            const std::array args{contract::SNamedArgument{"input", *arg}};
                            called = true; // conservative if a trusted callback throws
                            auto result =
                                invocation::Invoke(target.Binding, target.Endpoint, args, policy);
                            if (!result)
                            {
                                called = result.error().BehaviorCalled();
                                return std::unexpected(
                                    fail(current, result.error().Error, result.error()).error());
                            }
                            return std::move(*result);
                        };

                        const auto code = [&](EFrameOperation operation, EFrameDirection direction,
                                              std::span<const std::byte> bytes)
                            -> std::expected<invocation::InvocationOutputs, SInteractionFailure>
                        {
                            if (const auto admitted =
                                    check(EInteractionRole::Codec, codecParticipant);
                                !admitted)
                                return std::unexpected(fail(current, admitted.error()).error());
                            const SFrameRequest request{operation, direction, correlation, bytes};
                            const auto& req =
                                binding.RequestedContract().Signature().Inputs().front();
                            const auto value = information::SemanticValueView::Bind(
                                *req.Representation(), information::ValueView::Borrow(request));
                            if (!value)
                                return std::unexpected(fail(current, value.error()).error());
                            const std::array args{contract::SNamedArgument{"frame", *value}};
                            ++facts.CodecCalls; // conservative on exception
                            auto result = invocation::Invoke(binding, codec, args, policies.Codec);
                            if (!result)
                            {
                                if (!result.error().BehaviorCalled())
                                    --facts.CodecCalls;
                                return std::unexpected(
                                    fail(current, result.error().Error, result.error()).error());
                            }
                            return std::move(*result);
                        };

                        const auto bytesOf =
                            [](const invocation::InvocationOutputs& result, std::string_view name)
                        {
                            const auto* field = result.Find(name);
                            return field == nullptr
                                       ? nullptr
                                       : field->Value.NativeView().TryGet<InteractionBytes>();
                        };

                        const auto round = [&](const InteractionBytes& payload,
                                               EFrameDirection direction, SFrameProgress& progress)
                            -> std::expected<InteractionBytes, SInteractionFailure>
                        {
                            const bool request = direction == EFrameDirection::Request;
                            current = request ? EncodeRequest : EncodeReply;
                            if (payload.size() > limits.PayloadBytes)
                                return std::unexpected(
                                    fail(current, std::make_error_code(std::errc::value_too_large))
                                        .error());
                            const auto encoded = code(EFrameOperation::Encode, direction, payload);
                            if (!encoded)
                                return std::unexpected(encoded.error());
                            const auto* frame = bytesOf(*encoded, "bytes");
                            // Transfer only a bounded frame; malformed/truncated
                            // bounded frames are independently refused after receipt.
                            if (frame == nullptr || frame->empty() ||
                                frame->size() > limits.PayloadBytes + InteractionHeaderBytes)
                                return std::unexpected(
                                    fail(current, std::make_error_code(std::errc::invalid_argument))
                                        .error());
                            current = request ? TransferRequest : TransferReply;
                            if (const auto admitted =
                                    check(EInteractionRole::Codec, codecParticipant);
                                !admitted)
                                return std::unexpected(fail(current, admitted.error()).error());
                            if (const auto admitted =
                                    request ? check(EInteractionRole::Initiator, initiator)
                                            : check(EInteractionRole::Responder, responder);
                                !admitted)
                                return std::unexpected(fail(current, admitted.error()).error());
                            if (const auto admitted =
                                    request ? check(EInteractionRole::Responder, responder)
                                            : check(EInteractionRole::Initiator, initiator);
                                !admitted)
                                return std::unexpected(fail(current, admitted.error()).error());
                            InteractionBytes received(frame->size());
                            auto stream = execution::ByteStream::Create(limits.BufferBytes);
                            if (!stream)
                                return std::unexpected(fail(current, stream.error()).error());
                            const auto transfer = detail::TransferFrame(
                                **stream, *frame, received, direction, control, progress,
                                policies.Observe, policies.Context);
                            if (!transfer)
                                return std::unexpected(fail(current, transfer.error()).error());
                            current = request ? DecodeRequest : DecodeReply;
                            if (!detail::ValidFrame(received, direction, correlation,
                                                    payload.size()))
                                return std::unexpected(
                                    fail(current, std::make_error_code(std::errc::invalid_argument))
                                        .error());
                            const auto decoded = code(EFrameOperation::Decode, direction, received);
                            if (!decoded)
                                return std::unexpected(decoded.error());
                            const auto* data = bytesOf(*decoded, "bytes");
                            // The local profile observes both endpoints and can
                            // independently verify lossless coding, not merely
                            // trust the provider's claimed successful decoding.
                            if (data == nullptr || !std::ranges::equal(*data, payload))
                                return std::unexpected(
                                    fail(current, std::make_error_code(std::errc::invalid_argument))
                                        .error());
                            return *data;
                        };

                        current = Initiator;
                        const auto produced =
                            participant(initiator, EInteractionRole::Initiator, input,
                                        policies.Initiator, facts.InitiatorMayHaveRun);
                        if (!produced)
                            return InteractionResult{std::unexpected(produced.error())};
                        const auto* request = bytesOf(*produced, "output");
                        if (request == nullptr)
                            return fail(current, make_error_code(EErrorCode::InvalidState));
                        auto delivered = round(*request, EFrameDirection::Request, facts.Request);
                        if (!delivered)
                            return InteractionResult{std::unexpected(delivered.error())};
                        current = Responder;
                        const auto answered =
                            participant(responder, EInteractionRole::Responder, *delivered,
                                        policies.Responder, facts.ResponderMayHaveRun);
                        if (!answered)
                            return InteractionResult{std::unexpected(answered.error())};
                        const auto* reply = bytesOf(*answered, "output");
                        if (reply == nullptr)
                            return fail(current, make_error_code(EErrorCode::InvalidState));
                        auto returned = round(*reply, EFrameDirection::Reply, facts.Reply);
                        if (!returned)
                            return InteractionResult{std::unexpected(returned.error())};
                        current = Validation;
                        if (const auto admitted = check(EInteractionRole::Initiator, initiator);
                            !admitted)
                            return fail(current, admitted.error());
                        const auto& requirement =
                            responder.Binding.RequestedContract().Signature().Outputs().front();
                        const auto valid = information::SemanticValueView::Bind(
                            *requirement.Representation(),
                            information::ValueView::Borrow(*returned));
                        if (!valid)
                            return fail(current, valid.error());
                        const std::array replyArguments{contract::SNamedArgument{"output", *valid}};
                        if (const auto checked = contract::ValidateOutputs(
                                responder.Binding.RequestedContract().Signature(), replyArguments,
                                policies.Responder.Arguments);
                            !checked)
                            return fail(current, checked.error());
                        if (const auto boundary = detail::InteractionBoundary(control); !boundary)
                            return fail(current, boundary.error());
                        return InteractionResult{SInteractionSuccess{std::move(*returned), facts}};
                    });
                if (!selectedResult)
                    return fail(Admission, selectedResult.error());
                return std::move(*selectedResult);
            }
            catch (...)
            {
                return fail(current, make_error_code(EErrorCode::InvalidState), {},
                            std::current_exception());
            }
        }
    };
} // namespace ue::extension
