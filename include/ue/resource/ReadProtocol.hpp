#pragma once

#include <ue/boundary/Frame.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ue::resource
{
    inline constexpr SVersion ReadProtocolV1{1, 0, 0};
    inline constexpr std::size_t MaximumReadBytes = 4096;
    inline constexpr std::size_t ReadBodyLimit = MaximumReadBytes + 128;
    inline constexpr std::size_t ReadFrameCapacity = boundary::FrameHeaderSize + ReadBodyLimit;

    // Opaque labels are scoped to one admitted channel. They confer no authority.
    struct SReadIdentity
    {
        std::uint64_t Session = 0;
        std::uint64_t Resource = 0;
        std::uint64_t Request = 0;
        bool operator==(const SReadIdentity&) const = default;
    };

    struct SReadRequest
    {
        SReadIdentity Identity;
        std::uint32_t Count = 0;
    };

    struct SReadReplyView
    {
        SReadIdentity Identity;
        std::span<const std::byte> Bytes;
    };

    namespace detail
    {
        inline constexpr std::string_view ReadRequestId = "ue.resource.read_request";
        inline constexpr std::string_view ReadReplyId = "ue.resource.read_reply";
        inline constexpr std::size_t IdentitySize = 24;
        inline constexpr std::size_t RequestSize = IdentitySize + 4;

        [[nodiscard]] constexpr bool ValidIdentity(SReadIdentity identity) noexcept
        {
            return identity.Session && identity.Resource && identity.Request;
        }

        [[nodiscard]] inline std::unexpected<std::error_code> ProtocolError() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        }

        constexpr void WriteIdentity(std::span<std::byte> bytes, SReadIdentity identity) noexcept
        {
            boundary::detail::WriteUnsigned(bytes.first(8), identity.Session);
            boundary::detail::WriteUnsigned(bytes.subspan(8, 8), identity.Resource);
            boundary::detail::WriteUnsigned(bytes.subspan(16, 8), identity.Request);
        }

        [[nodiscard]] constexpr SReadIdentity
        ReadIdentity(std::span<const std::byte> bytes) noexcept
        {
            return {boundary::detail::ReadUnsigned(bytes.first(8)),
                    boundary::detail::ReadUnsigned(bytes.subspan(8, 8)),
                    boundary::detail::ReadUnsigned(bytes.subspan(16, 8))};
        }

        [[nodiscard]] inline TResult<boundary::SFrameView>
        Decode(std::span<const std::byte> input, std::string_view semantic) noexcept
        {
            auto frame = boundary::DecodeFrame(input, ReadBodyLimit);
            if (!frame)
                return std::unexpected(frame.error());
            if (frame->SemanticId != semantic ||
                frame->RepresentationId != boundary::BytesRepresentation ||
                !boundary::detail::VersionOne(frame->SemanticVersion) ||
                !boundary::detail::VersionOne(frame->RepresentationVersion))
                return ProtocolError();
            return frame;
        }
    } // namespace detail

    [[nodiscard]] inline TResult<std::size_t>
    EncodeReadRequest(const SReadRequest& request, std::span<std::byte> output) noexcept
    {
        if (!detail::ValidIdentity(request.Identity) || !request.Count ||
            request.Count > MaximumReadBytes)
            return detail::ProtocolError();
        std::array<std::byte, detail::RequestSize> payload{};
        detail::WriteIdentity(payload, request.Identity);
        boundary::detail::WriteUnsigned(std::span{payload}.last(4), request.Count);
        return boundary::EncodeFrame({detail::ReadRequestId,
                                      boundary::BytesRepresentation,
                                      ReadProtocolV1,
                                      {1, 0, 0},
                                      payload},
                                     output, ReadBodyLimit);
    }

    [[nodiscard]] inline TResult<SReadRequest>
    DecodeReadRequest(std::span<const std::byte> input) noexcept
    {
        const auto frame = detail::Decode(input, detail::ReadRequestId);
        if (!frame)
            return std::unexpected(frame.error());
        if (frame->Payload.size() != detail::RequestSize)
            return detail::ProtocolError();
        const auto identity = detail::ReadIdentity(frame->Payload);
        const auto count = boundary::detail::ReadUnsigned(frame->Payload.last(4));
        if (!detail::ValidIdentity(identity) || !count || count > MaximumReadBytes)
            return detail::ProtocolError();
        return SReadRequest{identity, static_cast<std::uint32_t>(count)};
    }

    // Payload and output must not overlap. The result echoes the exact request.
    [[nodiscard]] inline TResult<std::size_t> EncodeReadReply(const SReadReplyView& reply,
                                                              std::span<std::byte> output) noexcept
    {
        if (!detail::ValidIdentity(reply.Identity) || reply.Bytes.size() > MaximumReadBytes)
            return detail::ProtocolError();
        std::array<std::byte, detail::IdentitySize + MaximumReadBytes> payload{};
        detail::WriteIdentity(payload, reply.Identity);
        std::copy(reply.Bytes.begin(), reply.Bytes.end(), payload.begin() + detail::IdentitySize);
        return boundary::EncodeFrame(
            {detail::ReadReplyId,
             boundary::BytesRepresentation,
             ReadProtocolV1,
             {1, 0, 0},
             std::span{payload}.first(detail::IdentitySize + reply.Bytes.size())},
            output, ReadBodyLimit);
    }

    // The returned data borrows the input. Reject mismatched or oversized replies.
    [[nodiscard]] inline TResult<SReadReplyView>
    DecodeReadReply(std::span<const std::byte> input, const SReadRequest& expected) noexcept
    {
        const auto frame = detail::Decode(input, detail::ReadReplyId);
        if (!frame)
            return std::unexpected(frame.error());
        if (!detail::ValidIdentity(expected.Identity) || !expected.Count ||
            expected.Count > MaximumReadBytes || frame->Payload.size() < detail::IdentitySize)
            return detail::ProtocolError();
        const auto identity = detail::ReadIdentity(frame->Payload);
        const auto bytes = frame->Payload.subspan(detail::IdentitySize);
        if (identity != expected.Identity || bytes.size() > expected.Count)
            return detail::ProtocolError();
        return SReadReplyView{identity, bytes};
    }
} // namespace ue::resource
