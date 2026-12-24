#pragma once

#include <ue/boundary/Frame.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <system_error>

namespace ue::instance::detail
{
    // The caller supplies its own protocol identity, message grammar and storage bound.
    // No authentication, admission or session-state decision is made here.
    template <std::size_t Capacity, typename TKind>
    [[nodiscard]] TResult<std::size_t>
    EncodeSessionMessage(TKind kind, std::span<const std::byte> bytes, std::size_t expected,
                         std::string_view protocol, SVersion version, std::span<std::byte> frame,
                         std::size_t bodyLimit) noexcept
    {
        if (!expected || bytes.size() != expected || bytes.size() >= Capacity)
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        std::array<std::byte, Capacity> payload{};
        payload[0] = static_cast<std::byte>(kind);
        std::copy(bytes.begin(), bytes.end(), payload.begin() + 1);
        return boundary::EncodeFrame({protocol,
                                      boundary::BytesRepresentation,
                                      version,
                                      {1, 0, 0},
                                      std::span{payload}.first(bytes.size() + 1)},
                                     frame, bodyLimit);
    }

    template <typename TMessage, typename TKind>
    [[nodiscard]] TResult<TMessage>
    DecodeSessionMessage(std::span<const std::byte> storage, std::string_view protocol,
                         std::size_t bodyLimit, std::size_t (*payloadSize)(TKind) noexcept) noexcept
    {
        const auto frame = boundary::DecodeFrame(storage, bodyLimit);
        if (!frame || frame->SemanticId != protocol ||
            frame->RepresentationId != boundary::BytesRepresentation ||
            !boundary::detail::VersionOne(frame->SemanticVersion) ||
            !boundary::detail::VersionOne(frame->RepresentationVersion) || frame->Payload.empty())
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        const auto kind = static_cast<TKind>(std::to_integer<std::uint8_t>(frame->Payload[0]));
        if (!payloadSize(kind) || frame->Payload.size() != 1 + payloadSize(kind))
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        return TMessage{kind, frame->Payload.subspan(1)};
    }
} // namespace ue::instance::detail
