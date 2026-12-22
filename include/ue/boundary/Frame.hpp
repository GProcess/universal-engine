#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ue::boundary
{
    inline constexpr std::size_t FrameHeaderSize = 12;
    inline constexpr std::size_t FrameMetadataSize = 28;
    inline constexpr std::size_t DefaultBodyLimit = 1024 * 1024;
    inline constexpr std::size_t MaximumBodyLimit = 16 * 1024 * 1024;
    inline constexpr std::size_t MaximumIdentitySize = 255;

    // Views borrow immutable storage. The owner must preserve it during use.
    struct SFrameView
    {
        std::string_view SemanticId;
        std::string_view RepresentationId;
        SVersion SemanticVersion;
        SVersion RepresentationVersion;
        std::span<const std::byte> Payload;
    };

    namespace detail
    {
        inline constexpr std::array Magic{std::byte{0x55}, std::byte{0x45}, std::byte{0x42},
                                          std::byte{0x46}};

        [[nodiscard]] inline std::unexpected<std::error_code> Invalid() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        [[nodiscard]] inline std::unexpected<std::error_code> TooLarge() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::message_size));
        }

        [[nodiscard]] constexpr bool ValidLimit(std::size_t limit) noexcept
        {
            return limit >= FrameMetadataSize + 6 && limit <= MaximumBodyLimit;
        }

        [[nodiscard]] constexpr bool ValidIdentity(std::string_view id) noexcept
        {
            return id.size() <= MaximumIdentitySize &&
                   information::detail::IsCanonicalQualifiedId(id);
        }

        [[nodiscard]] constexpr std::uint64_t
        ReadUnsigned(std::span<const std::byte> bytes) noexcept
        {
            std::uint64_t value = 0;
            for (const auto byte : bytes)
            {
                value = (value << 8U) | std::to_integer<std::uint64_t>(byte);
            }
            return value;
        }

        constexpr void WriteUnsigned(std::span<std::byte> bytes, std::uint64_t value) noexcept
        {
            for (std::size_t index = bytes.size(); index != 0; --index)
            {
                bytes[index - 1] = static_cast<std::byte>(value & 0xffU);
                value >>= 8U;
            }
        }

        [[nodiscard]] constexpr SVersion ReadVersion(std::span<const std::byte> bytes) noexcept
        {
            return {static_cast<std::uint32_t>(ReadUnsigned(bytes.first(4))),
                    static_cast<std::uint32_t>(ReadUnsigned(bytes.subspan(4, 4))),
                    static_cast<std::uint32_t>(ReadUnsigned(bytes.subspan(8, 4)))};
        }

        constexpr void WriteVersion(std::span<std::byte> bytes, SVersion version) noexcept
        {
            WriteUnsigned(bytes.first(4), version.Major);
            WriteUnsigned(bytes.subspan(4, 4), version.Minor);
            WriteUnsigned(bytes.subspan(8, 4), version.Patch);
        }

        [[nodiscard]] inline std::string_view Text(std::span<const std::byte> bytes) noexcept
        {
            return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
        }

        [[nodiscard]] constexpr bool VersionOne(SVersion version) noexcept
        {
            return version.Major == 1 && version.Minor == 0 && version.Patch == 0;
        }
    } // namespace detail

    // Exactly one header; validate before any allocation based on its length.
    [[nodiscard]] inline TResult<std::size_t>
    InspectHeader(std::span<const std::byte> header,
                  std::size_t bodyLimit = DefaultBodyLimit) noexcept
    {
        if (!detail::ValidLimit(bodyLimit) || header.size() != FrameHeaderSize ||
            !std::equal(detail::Magic.begin(), detail::Magic.end(), header.begin()))
        {
            return detail::Invalid();
        }
        if (detail::ReadUnsigned(header.subspan(4, 2)) != 1 ||
            detail::ReadUnsigned(header.subspan(6, 2)) != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
        }
        const auto size = detail::ReadUnsigned(header.subspan(8, 4));
        if (size < FrameMetadataSize + 6)
        {
            return detail::Invalid();
        }
        if (size > bodyLimit)
        {
            return detail::TooLarge();
        }
        return static_cast<std::size_t>(size);
    }

    [[nodiscard]] inline TResult<std::size_t>
    EncodedSize(const SFrameView& frame, std::size_t bodyLimit = DefaultBodyLimit) noexcept
    {
        if (!detail::ValidLimit(bodyLimit) || !detail::ValidIdentity(frame.SemanticId) ||
            !detail::ValidIdentity(frame.RepresentationId))
        {
            return detail::Invalid();
        }
        const auto metadata =
            FrameMetadataSize + frame.SemanticId.size() + frame.RepresentationId.size();
        if (metadata > bodyLimit || frame.Payload.size() > bodyLimit - metadata)
        {
            return detail::TooLarge();
        }
        return FrameHeaderSize + metadata + frame.Payload.size();
    }

    // A view borrows the descriptor's identities and the payload. The caller
    // must keep both alive and unchanged, including across encoding.
    [[nodiscard]] inline TResult<SFrameView>
    MakeFrameView(const information::RepresentationDescriptor& descriptor,
                  std::span<const std::byte> payload,
                  std::size_t bodyLimit = DefaultBodyLimit) noexcept
    {
        if (!descriptor.HasValue())
            return detail::Invalid();
        const SFrameView frame{descriptor.SemanticId().Text(), descriptor.Id().Text(),
                               descriptor.SemanticVersion(), descriptor.Version(), payload};
        const auto size = EncodedSize(frame, bodyLimit);
        if (!size)
            return std::unexpected(size.error());
        return frame;
    }

    TResult<SFrameView> MakeFrameView(const information::RepresentationDescriptor&&,
                                      std::span<const std::byte>,
                                      std::size_t = DefaultBodyLimit) = delete;

    // Explicitly reconstruct owned descriptor metadata, never a native
    // association or a claim of semantic compatibility.
    [[nodiscard]] inline TResult<information::RepresentationDescriptor>
    DescribeFrame(const SFrameView& frame)
    {
        if (!detail::ValidIdentity(frame.SemanticId) ||
            !detail::ValidIdentity(frame.RepresentationId))
            return detail::Invalid();
        try
        {
            auto semantic = information::SemanticTypeId::Parse(frame.SemanticId);
            auto representation = information::RepresentationId::Parse(frame.RepresentationId);
            if (!semantic)
                return std::unexpected(semantic.error());
            if (!representation)
                return std::unexpected(representation.error());
            auto type = information::SemanticTypeDescriptor::Create(std::move(*semantic),
                                                                    frame.SemanticVersion);
            if (!type)
                return std::unexpected(type.error());
            return information::RepresentationDescriptor::Create(
                std::move(*representation), frame.RepresentationVersion, *type);
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }

    // Output must not overlap any input view. Failure leaves output unchanged.
    [[nodiscard]] inline TResult<std::size_t>
    EncodeFrame(const SFrameView& frame, std::span<std::byte> output,
                std::size_t bodyLimit = DefaultBodyLimit) noexcept
    {
        const auto size = EncodedSize(frame, bodyLimit);
        if (!size)
        {
            return std::unexpected(size.error());
        }
        if (output.size() < *size)
        {
            return detail::TooLarge();
        }
        std::copy(detail::Magic.begin(), detail::Magic.end(), output.begin());
        detail::WriteUnsigned(output.subspan(4, 2), 1);
        detail::WriteUnsigned(output.subspan(6, 2), 0);
        detail::WriteUnsigned(output.subspan(8, 4), *size - FrameHeaderSize);
        auto body = output.subspan(FrameHeaderSize);
        detail::WriteUnsigned(body.first(2), frame.SemanticId.size());
        detail::WriteUnsigned(body.subspan(2, 2), frame.RepresentationId.size());
        detail::WriteVersion(body.subspan(4, 12), frame.SemanticVersion);
        detail::WriteVersion(body.subspan(16, 12), frame.RepresentationVersion);
        auto data = body.subspan(FrameMetadataSize);
        const auto semantic =
            std::as_bytes(std::span{frame.SemanticId.data(), frame.SemanticId.size()});
        const auto representation =
            std::as_bytes(std::span{frame.RepresentationId.data(), frame.RepresentationId.size()});
        std::copy(semantic.begin(), semantic.end(), data.begin());
        data = data.subspan(semantic.size());
        std::copy(representation.begin(), representation.end(), data.begin());
        data = data.subspan(representation.size());
        std::copy(frame.Payload.begin(), frame.Payload.end(), data.begin());
        return *size;
    }

    // Structural validation only; the consumer explicitly validates payload semantics.
    [[nodiscard]] inline TResult<SFrameView>
    DecodeFrame(std::span<const std::byte> input, std::size_t bodyLimit = DefaultBodyLimit) noexcept
    {
        if (input.size() < FrameHeaderSize)
        {
            return detail::Invalid();
        }
        const auto size = InspectHeader(input.first(FrameHeaderSize), bodyLimit);
        if (!size)
        {
            return std::unexpected(size.error());
        }
        const auto body = input.subspan(FrameHeaderSize);
        if (body.size() != *size)
        {
            return detail::Invalid();
        }
        const auto semanticSize = static_cast<std::size_t>(detail::ReadUnsigned(body.first(2)));
        const auto representationSize =
            static_cast<std::size_t>(detail::ReadUnsigned(body.subspan(2, 2)));
        const auto data = body.subspan(FrameMetadataSize);
        if (semanticSize > MaximumIdentitySize || representationSize > MaximumIdentitySize ||
            semanticSize > data.size() || representationSize > data.size() - semanticSize)
        {
            return detail::Invalid();
        }
        const auto semantic = detail::Text(data.first(semanticSize));
        const auto representation = detail::Text(data.subspan(semanticSize, representationSize));
        if (!detail::ValidIdentity(semantic) || !detail::ValidIdentity(representation))
        {
            return detail::Invalid();
        }
        return SFrameView{semantic, representation, detail::ReadVersion(body.subspan(4, 12)),
                          detail::ReadVersion(body.subspan(16, 12)),
                          data.subspan(semanticSize + representationSize)};
    }

    [[nodiscard]] constexpr bool IsUtf8(std::span<const std::byte> bytes) noexcept
    {
        std::size_t index = 0;
        while (index < bytes.size())
        {
            const auto first = std::to_integer<unsigned int>(bytes[index++]);
            if (first < 0x80)
            {
                continue;
            }
            unsigned int count = 0;
            unsigned int lower = 0x80;
            unsigned int upper = 0xbf;
            if (first >= 0xc2 && first <= 0xdf)
            {
                count = 1;
            }
            else if (first >= 0xe0 && first <= 0xef)
            {
                count = 2;
                if (first == 0xe0)
                    lower = 0xa0;
                if (first == 0xed)
                    upper = 0x9f;
            }
            else if (first >= 0xf0 && first <= 0xf4)
            {
                count = 3;
                if (first == 0xf0)
                    lower = 0x90;
                if (first == 0xf4)
                    upper = 0x8f;
            }
            else
            {
                return false;
            }
            if (count > bytes.size() - index)
            {
                return false;
            }
            const auto second = std::to_integer<unsigned int>(bytes[index++]);
            if (second < lower || second > upper)
            {
                return false;
            }
            for (unsigned int rest = 1; rest < count; ++rest)
            {
                const auto next = std::to_integer<unsigned int>(bytes[index++]);
                if (next < 0x80 || next > 0xbf)
                    return false;
            }
        }
        return true;
    }

    inline constexpr std::string_view BytesRepresentation = "ue.boundary.bytes";
    inline constexpr std::string_view Utf8Representation = "ue.boundary.utf8";
    inline constexpr std::string_view UInt64Representation = "ue.boundary.uint64_be";

    // The association must check the expected semantic identity/version as well.
    using PayloadValidator = bool (*)(const SFrameView&, void*) noexcept;

    [[nodiscard]] inline TResult<void> ValidatePayload(const SFrameView& frame,
                                                       PayloadValidator association,
                                                       void* context = nullptr) noexcept
    {
        if (!detail::ValidIdentity(frame.SemanticId) ||
            !detail::ValidIdentity(frame.RepresentationId) || !association)
        {
            return detail::Invalid();
        }
        const auto id = frame.RepresentationId;
        if (id == BytesRepresentation || id == Utf8Representation || id == UInt64Representation)
        {
            if (!detail::VersionOne(frame.RepresentationVersion))
                return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
            if ((id == Utf8Representation && !IsUtf8(frame.Payload)) ||
                (id == UInt64Representation && frame.Payload.size() != 8))
                return detail::Invalid();
        }
        // Custom representations require explicit consumer-provided validation.
        if (!association(frame, context))
            return detail::Invalid();
        return {};
    }

    [[nodiscard]] constexpr std::array<std::byte, 8> EncodeUInt64(std::uint64_t value) noexcept
    {
        std::array<std::byte, 8> bytes{};
        detail::WriteUnsigned(bytes, value);
        return bytes;
    }

    [[nodiscard]] inline TResult<std::uint64_t>
    DecodeUInt64(std::span<const std::byte> bytes) noexcept
    {
        if (bytes.size() != 8)
            return detail::Invalid();
        return detail::ReadUnsigned(bytes);
    }

    // Explicit ownership; re-decode to acquire views, never retain a view across a move.
    [[nodiscard]] inline TResult<std::vector<std::byte>>
    CopyFrame(std::span<const std::byte> input, std::size_t bodyLimit = DefaultBodyLimit)
    {
        const auto checked = DecodeFrame(input, bodyLimit);
        if (!checked)
        {
            return std::unexpected(checked.error());
        }
        try
        {
            return std::vector<std::byte>(input.begin(), input.end());
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::boundary
