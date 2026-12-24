#include "FramedBenchmarkOperations.hpp"

namespace ue::benchmarks::framed
{
    bool Direct(examples::framed::SFixture& f)
    {
        namespace ext = ue::extension;
        using ext::InteractionBytes;
        const auto policies = f.Policies();
        const contributions::SContributionRegistration registration{
            f.ProviderView, contributions::EContributionAvailability::Available};
        const auto check = [&](ext::EInteractionRole role,
                               const contributions::ContributionBinding& binding,
                               const invocation::InvocationEndpoint& endpoint)
        {
            return policies.Point(ext::EPointAction::Consume, f.Definition, &registration) &&
                   endpoint.CheckBinding(binding) &&
                   policies.Authorize(role, binding, endpoint, 42, policies.Context);
        };
        const auto participant =
            [&](ext::EInteractionRole role, const contributions::ContributionBinding& binding,
                const invocation::InvocationEndpoint& endpoint, const InteractionBytes& input,
                invocation::SInvocationPolicy policy) -> TResult<invocation::InvocationOutputs>
        {
            if (!check(role, binding, endpoint))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            const auto value = information::SemanticValueView::Bind(
                                   f.Payload, information::ValueView::Borrow(input))
                                   .value();
            const std::array args{contract::SNamedArgument{"input", value}};
            auto result = invocation::Invoke(binding, endpoint, args, policy);
            if (!result)
                return std::unexpected(result.error().Error);
            return std::move(*result);
        };
        const auto code =
            [&](ext::EFrameOperation operation, ext::EFrameDirection direction,
                const InteractionBytes& bytes) -> TResult<invocation::InvocationOutputs>
        {
            if (!check(ext::EInteractionRole::Codec, f.ProviderBinding, f.CodecEndpoint))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            const ext::SFrameRequest request{operation, direction, 42, bytes};
            const auto value = information::SemanticValueView::Bind(
                                   f.Request, information::ValueView::Borrow(request))
                                   .value();
            const std::array args{contract::SNamedArgument{"frame", value}};
            auto result =
                invocation::Invoke(f.ProviderBinding, f.CodecEndpoint, args, policies.Codec);
            if (!result)
                return std::unexpected(result.error().Error);
            return std::move(*result);
        };
        const auto bytesOf = [](const invocation::InvocationOutputs& result, std::string_view name)
        {
            const auto* field = result.Find(name);
            return field == nullptr ? nullptr
                                    : field->Value.NativeView().TryGet<InteractionBytes>();
        };
        if (!ext::detail::CodecProfile(f.View) ||
            !ext::detail::PayloadProfile(f.ParticipantContract.View) ||
            !check(ext::EInteractionRole::Codec, f.ProviderBinding, f.CodecEndpoint) ||
            !check(ext::EInteractionRole::Initiator, f.FirstBinding, f.FirstEndpoint) ||
            !check(ext::EInteractionRole::Responder, f.SecondBinding, f.SecondEndpoint))
            return false;
        const auto transfer = [&](ext::EFrameDirection direction,
                                  const InteractionBytes& payload) -> TResult<InteractionBytes>
        {
            if (payload.size() > 64)
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            const auto encoded = code(ext::EFrameOperation::Encode, direction, payload);
            const auto* frame = encoded ? bytesOf(*encoded, "bytes") : nullptr;
            if (frame == nullptr || frame->empty() ||
                frame->size() > 64 + ext::InteractionHeaderBytes)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            if (!check(ext::EInteractionRole::Codec, f.ProviderBinding, f.CodecEndpoint) ||
                !check(ext::EInteractionRole::Initiator, f.FirstBinding, f.FirstEndpoint) ||
                !check(ext::EInteractionRole::Responder, f.SecondBinding, f.SecondEndpoint))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            InteractionBytes received(frame->size());
            auto stream = execution::ByteStream::Create(3);
            if (!stream)
                return std::unexpected(stream.error());
            ext::SFrameProgress progress{};
            const auto moved =
                ext::detail::TransferFrame(**stream, *frame, received, direction, {}, progress,
                                           policies.Observe, policies.Context);
            if (!moved || !ext::detail::ValidFrame(received, direction, 42, payload.size()))
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto decoded = code(ext::EFrameOperation::Decode, direction, received);
            const auto* data = decoded ? bytesOf(*decoded, "bytes") : nullptr;
            if (data == nullptr || *data != payload)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            return *data;
        };
        const auto request = participant(ext::EInteractionRole::Initiator, f.FirstBinding,
                                         f.FirstEndpoint, f.Input, policies.Initiator);
        const auto* requestBytes = request ? bytesOf(*request, "output") : nullptr;
        if (requestBytes == nullptr)
            return false;
        const auto delivered = transfer(ext::EFrameDirection::Request, *requestBytes);
        if (!delivered)
            return false;
        const auto answer = participant(ext::EInteractionRole::Responder, f.SecondBinding,
                                        f.SecondEndpoint, *delivered, policies.Responder);
        const auto* answerBytes = answer ? bytesOf(*answer, "output") : nullptr;
        if (answerBytes == nullptr)
            return false;
        const auto reply = transfer(ext::EFrameDirection::Reply, *answerBytes);
        if (!reply || !check(ext::EInteractionRole::Initiator, f.FirstBinding, f.FirstEndpoint))
            return false;
        const auto value =
            information::SemanticValueView::Bind(f.Payload, information::ValueView::Borrow(*reply));
        if (!value)
            return false;
        const std::array args{contract::SNamedArgument{"output", *value}};
        return contract::ValidateOutputs(f.ParticipantContract.Signature, args,
                                         policies.Responder.Arguments) &&
               *reply == InteractionBytes{std::byte{4}, std::byte{3}, std::byte{2}, std::byte{1}};
    }

    bool Mediated(examples::framed::SFixture& f)
    {
        const auto result = f.Exchange();
        return result && result->Facts.Request.EndOfStream && result->Facts.Reply.EndOfStream &&
               result->Reply == extension::InteractionBytes{std::byte{4}, std::byte{3},
                                                            std::byte{2}, std::byte{1}};
    }
} // namespace ue::benchmarks::framed
