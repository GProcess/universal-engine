#pragma once

#include "BoundedExchange.hpp"

namespace ue::interop::protocol
{
    namespace wire = process::interaction;
    inline constexpr std::string_view Identity = "ue.process.bounded_interaction";
    inline constexpr SVersion Version{1, 0, 0};
    inline constexpr std::size_t MaximumRequest = wire::EnvelopeSize + 2 + MaximumFrameSize;
    inline constexpr std::size_t RequestCapacity =
        boundary::FrameHeaderSize + boundary::FrameMetadataSize + Identity.size() +
        boundary::BytesRepresentation.size() + MaximumRequest;
    static_assert(RequestCapacity - boundary::FrameHeaderSize <= wire::BodyLimit);

    // Input is already validated against the selected host association by the session.
    // The local scratch buffers never overlap caller storage.
    [[nodiscard]] inline TResult<std::size_t> EncodeRequest(std::uint64_t request,
                                                            std::uint32_t ordinal,
                                                            std::span<const std::byte> input,
                                                            std::span<std::byte> output) noexcept
    {
        if (request == 0 && (ordinal != 0 || !input.empty()))
            return detail::Invalid();
        if (request != 0 && (ordinal >= wire::MaxContributions || input.empty()))
            return detail::Invalid();
        if (input.size() > MaximumFrameSize)
            return detail::TooLarge();
        std::array<std::byte, MaximumRequest> payload;
        payload[0] =
            static_cast<std::byte>(request ? wire::EMessage::Invoke : wire::EMessage::Hello);
        boundary::detail::WriteUnsigned(std::span{payload}.subspan(1, 8), request);
        auto size = wire::EnvelopeSize;
        if (request)
        {
            boundary::detail::WriteUnsigned(std::span{payload}.subspan(size, 2), ordinal);
            size += 2;
            std::copy(input.begin(), input.end(), payload.begin() + wire::EnvelopeSize + 2);
            size += input.size();
        }
        return boundary::EncodeFrame({Identity,
                                      boundary::BytesRepresentation,
                                      Version,
                                      {1, 0, 0},
                                      std::span{payload}.first(size)},
                                     output, wire::BodyLimit);
    }

    // Only replies are legal on the host's receive direction. No scalar codec fallback.
    [[nodiscard]] inline TResult<wire::SMessageView> DecodeReply(std::span<const std::byte> bytes,
                                                                 std::uint64_t expected) noexcept
    {
        auto frame = boundary::DecodeFrame(bytes, wire::BodyLimit);
        if (!frame)
            return std::unexpected(frame.error());
        if (frame->SemanticId != Identity ||
            frame->RepresentationId != boundary::BytesRepresentation ||
            frame->Payload.size() < wire::EnvelopeSize)
            return detail::ProtocolError();
        if (!detail::EqualVersion(frame->SemanticVersion, Version) ||
            !boundary::detail::VersionOne(frame->RepresentationVersion))
            return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
        const auto request = boundary::detail::ReadUnsigned(frame->Payload.subspan(1, 8));
        if (request != expected)
            return detail::ProtocolError();
        const wire::SMessageView result{static_cast<wire::EMessage>(frame->Payload.front()),
                                        request, frame->Payload.subspan(wire::EnvelopeSize)};
        if (expected == 0)
        {
            if (result.Kind != wire::EMessage::Catalog || !wire::CatalogCount(result.Payload))
                return detail::ProtocolError();
        }
        else if (result.Kind == wire::EMessage::Failure)
        {
            if (!wire::ValidateMessage(result))
                return detail::ProtocolError();
        }
        else if (result.Kind != wire::EMessage::Result || result.Payload.empty() ||
                 result.Payload.size() > MaximumFrameSize ||
                 !boundary::DecodeFrame(result.Payload,
                                        MaximumFrameSize - boundary::FrameHeaderSize))
            return detail::ProtocolError();
        return result;
    }

    [[nodiscard]] inline TResult<detail::ExchangeCatalog>
    BindCatalog(std::span<const std::byte> payload, std::span<const SExchange> definitions) noexcept
    {
        const auto count = wire::CatalogCount(payload);
        if (!count)
            return std::unexpected(count.error());
        detail::ExchangeCatalog catalog;
        for (std::size_t i = 0; i < *count; ++i)
        {
            const auto entry =
                payload.subspan(2 + i * wire::DescriptionSize, wire::DescriptionSize);
            if (entry[0] != static_cast<std::byte>(BoundedProfile))
                return detail::ProtocolError();
            const auto field = [entry](std::size_t index)
            {
                return wire::detail::ReadIdentity(
                    entry.subspan(25 + index * wire::IdentityFieldSize, wire::IdentityFieldSize));
            };
            const auto added = catalog.Append(
                {field(0), boundary::detail::ReadVersion(entry.subspan(1, 12)), field(1), field(2),
                 boundary::detail::ReadVersion(entry.subspan(13, 12))},
                definitions);
            if (!added)
                return std::unexpected(added.error());
        }
        return catalog;
    }
} // namespace ue::interop::protocol
