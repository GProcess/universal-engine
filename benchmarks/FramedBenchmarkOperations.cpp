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
        const auto participant = [&](ext::EInteractionRole role,
                                     const contributions::ContributionBinding& binding,
                                     const invocation::InvocationEndpoint& endpoint,
                                     const InteractionBytes& input, invocation::SInvocationPolicy policy)
            -> TResult<InteractionBytes>
        {
            if (!check(role, binding, endpoint))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            const auto value = information::SemanticValueView::Bind(
                f.Payload, information::ValueView::Borrow(input)).value();
            const std::array args{contract::SNamedArgument{"input", value}};
            const auto result = invocation::Invoke(binding, endpoint, args, policy);
            if (!result)
                return std::unexpected(result.error().Error);
            return *result->Find("output")->Value.NativeView().TryGet<InteractionBytes>();
        };
        const auto code = [&](ext::EFrameOperation operation, ext::EFrameDirection direction,
                              const InteractionBytes& bytes) -> TResult<InteractionBytes>
        {
            if (!check(ext::EInteractionRole::Codec, f.ProviderBinding, f.CodecEndpoint))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            const ext::SFrameRequest request{operation, direction, 42, bytes};
            const auto value = information::SemanticValueView::Bind(
                f.Request, information::ValueView::Borrow(request)).value();
            const std::array args{contract::SNamedArgument{"frame", value}};
            const auto result = invocation::Invoke(f.ProviderBinding, f.CodecEndpoint, args,
                                                   policies.Codec);
            if (!result)
                return std::unexpected(result.error().Error);
            return *result->Find("bytes")->Value.NativeView().TryGet<InteractionBytes>();
        };
        const auto transfer = [&](ext::EFrameDirection direction, const InteractionBytes& payload)
            -> TResult<InteractionBytes>
        {
            auto encoded = code(ext::EFrameOperation::Encode, direction, payload);
            if (!encoded || payload.size() > 64 || encoded->size() > 64 + ext::InteractionHeaderBytes)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            InteractionBytes received(encoded->size());
            auto stream = execution::ByteStream::Create(3);
            if (!stream)
                return std::unexpected(stream.error());
            ext::SFrameProgress progress{};
            const auto moved = ext::detail::TransferFrame(**stream, *encoded, received,
                direction, {}, progress, policies.Observe, policies.Context);
            if (!moved || !ext::detail::ValidFrame(received, direction, 42, payload.size()))
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            auto decoded = code(ext::EFrameOperation::Decode, direction, received);
            if (!decoded || *decoded != payload)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            return decoded;
        };
        const auto request = participant(ext::EInteractionRole::Initiator, f.FirstBinding,
                                         f.FirstEndpoint, f.Input, policies.Initiator);
        if (!request)
            return false;
        const auto delivered = transfer(ext::EFrameDirection::Request, *request);
        if (!delivered)
            return false;
        const auto answer = participant(ext::EInteractionRole::Responder, f.SecondBinding,
                                        f.SecondEndpoint, *delivered, policies.Responder);
        if (!answer)
            return false;
        const auto reply = transfer(ext::EFrameDirection::Reply, *answer);
        return reply && check(ext::EInteractionRole::Initiator, f.FirstBinding, f.FirstEndpoint) &&
               *reply == InteractionBytes{std::byte{4}, std::byte{3}, std::byte{2}, std::byte{1}};
    }

    bool Mediated(examples::framed::SFixture& f)
    {
        const auto result = f.Exchange();
        return result && result->Facts.Request.EndOfStream && result->Facts.Reply.EndOfStream &&
               result->Reply == extension::InteractionBytes{
                   std::byte{4}, std::byte{3}, std::byte{2}, std::byte{1}};
    }
} // namespace ue::benchmarks::framed
