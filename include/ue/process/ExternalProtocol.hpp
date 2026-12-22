#pragma once

#include <ue/boundary/Frame.hpp>
#include <ue/information/Compatibility.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace ue::process::interaction
{
    inline constexpr std::string_view ProtocolIdentity = "ue.process.interaction";
    inline constexpr SVersion ProtocolVersion{1, 0, 0};
    inline constexpr std::size_t BodyLimit = 32 * 1024;
    inline constexpr std::size_t EnvelopeSize = 9;
    inline constexpr std::size_t IdentityFieldSize = 128;
    inline constexpr std::size_t DescriptionSize = 25 + 3 * IdentityFieldSize;
    inline constexpr std::size_t MaxContributions = 64;
    inline constexpr std::size_t ScalarFrameCapacity = 128;

    enum class EMessage : std::uint8_t
    {
        Hello = 1,
        Catalog = 2,
        Invoke = 3,
        Effect = 4,
        EffectReply = 5,
        Result = 6,
        Failure = 7
    };

    enum class EProfile : std::uint8_t
    {
        Scalar = 1,
        ProtectedScalar = 2
    };

    enum class ERemoteFailure : std::uint64_t
    {
        InvalidInput = 1,
        ResourceExhausted = 2,
        ExecutionFailed = 3
    };

    struct SMessageView
    {
        EMessage Kind;
        std::uint64_t Request;
        std::span<const std::byte> Payload;
    };

    struct SDescriptionView
    {
        EProfile Profile;
        SVersion Version;
        SVersion ContractVersion;
        std::string_view Identity;
        std::string_view Kind;
        std::string_view Contract;
    };

    namespace detail
    {
        [[nodiscard]] inline std::unexpected<std::error_code> Invalid() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        }

        [[nodiscard]] constexpr bool ValidProfile(EProfile profile) noexcept
        {
            return profile == EProfile::Scalar || profile == EProfile::ProtectedScalar;
        }

        [[nodiscard]] constexpr bool ValidIdentity(std::string_view identity) noexcept
        {
            return identity.size() < IdentityFieldSize && boundary::detail::ValidIdentity(identity);
        }

        [[nodiscard]] inline std::string_view
        ReadIdentity(std::span<const std::byte> field) noexcept
        {
            const auto end = std::find(field.begin(), field.end(), std::byte{0});
            if (end == field.end() || !std::all_of(end, field.end(), [](std::byte value)
                                                   { return value == std::byte{0}; }))
                return {};
            return boundary::detail::Text(
                field.first(static_cast<std::size_t>(end - field.begin())));
        }

        inline void WriteIdentity(std::span<std::byte> field, std::string_view identity) noexcept
        {
            std::fill(field.begin(), field.end(), std::byte{0});
            const auto bytes = std::as_bytes(std::span{identity.data(), identity.size()});
            std::copy(bytes.begin(), bytes.end(), field.begin());
        }
    } // namespace detail

    [[nodiscard]] inline TResult<std::size_t>
    CatalogCount(std::span<const std::byte> payload) noexcept
    {
        if (payload.size() < 2)
            return detail::Invalid();
        const auto count = boundary::detail::ReadUnsigned(payload.first(2));
        if (count == 0 || count > MaxContributions || payload.size() != 2 + count * DescriptionSize)
            return detail::Invalid();
        return static_cast<std::size_t>(count);
    }

    [[nodiscard]] inline TResult<SDescriptionView>
    DecodeDescription(std::span<const std::byte> bytes) noexcept
    {
        if (bytes.size() != DescriptionSize)
            return detail::Invalid();
        const SDescriptionView view{
            static_cast<EProfile>(std::to_integer<std::uint8_t>(bytes[0])),
            boundary::detail::ReadVersion(bytes.subspan(1, 12)),
            boundary::detail::ReadVersion(bytes.subspan(13, 12)),
            detail::ReadIdentity(bytes.subspan(25, IdentityFieldSize)),
            detail::ReadIdentity(bytes.subspan(25 + IdentityFieldSize, IdentityFieldSize)),
            detail::ReadIdentity(bytes.subspan(25 + 2 * IdentityFieldSize, IdentityFieldSize))};
        if (!detail::ValidProfile(view.Profile) || !detail::ValidIdentity(view.Identity) ||
            !detail::ValidIdentity(view.Kind) || !detail::ValidIdentity(view.Contract))
            return detail::Invalid();
        return view;
    }

    // Input identities must not overlap output. Invalid input leaves output unchanged.
    [[nodiscard]] inline TResult<void> EncodeDescription(const SDescriptionView& view,
                                                         std::span<std::byte> output) noexcept
    {
        if (output.size() != DescriptionSize || !detail::ValidProfile(view.Profile) ||
            !detail::ValidIdentity(view.Identity) || !detail::ValidIdentity(view.Kind) ||
            !detail::ValidIdentity(view.Contract))
            return detail::Invalid();
        output[0] = static_cast<std::byte>(view.Profile);
        boundary::detail::WriteVersion(output.subspan(1, 12), view.Version);
        boundary::detail::WriteVersion(output.subspan(13, 12), view.ContractVersion);
        detail::WriteIdentity(output.subspan(25, IdentityFieldSize), view.Identity);
        detail::WriteIdentity(output.subspan(25 + IdentityFieldSize, IdentityFieldSize), view.Kind);
        detail::WriteIdentity(output.subspan(25 + 2 * IdentityFieldSize, IdentityFieldSize),
                              view.Contract);
        return {};
    }

    [[nodiscard]] inline TResult<void> ValidateMessage(const SMessageView& message) noexcept
    {
        const bool negotiation =
            message.Kind == EMessage::Hello || message.Kind == EMessage::Catalog;
        if ((message.Request == 0) != negotiation)
            return detail::Invalid();
        switch (message.Kind)
        {
        case EMessage::Hello:
            if (message.Payload.empty())
                return {};
            break;
        case EMessage::Catalog:
            if (const auto count = CatalogCount(message.Payload); count)
                return {};
            break;
        case EMessage::Invoke:
            if (message.Payload.size() == 10 &&
                boundary::detail::ReadUnsigned(message.Payload.first(2)) < MaxContributions)
                return {};
            break;
        case EMessage::Effect:
        case EMessage::EffectReply:
        case EMessage::Result:
            if (message.Payload.size() == 8)
                return {};
            break;
        case EMessage::Failure:
            if (const auto code = boundary::DecodeUInt64(message.Payload);
                code && *code >= 1 && *code <= 3)
                return {};
            break;
        }
        return detail::Invalid();
    }

    // Three nonoverlapping borrowed buffers: payload, envelope scratch, encoded frame.
    // Scratch may change even if the encoded output is too small.
    [[nodiscard]] inline TResult<std::size_t> EncodeMessage(const SMessageView& message,
                                                            std::span<std::byte> scratch,
                                                            std::span<std::byte> output) noexcept
    {
        if (const auto checked = ValidateMessage(message); !checked)
            return std::unexpected(checked.error());
        if (scratch.size() < EnvelopeSize + message.Payload.size())
            return std::unexpected(std::make_error_code(std::errc::message_size));
        scratch = scratch.first(EnvelopeSize + message.Payload.size());
        scratch[0] = static_cast<std::byte>(message.Kind);
        boundary::detail::WriteUnsigned(scratch.subspan(1, 8), message.Request);
        std::copy(message.Payload.begin(), message.Payload.end(), scratch.begin() + EnvelopeSize);
        return boundary::EncodeFrame(
            {ProtocolIdentity, boundary::BytesRepresentation, ProtocolVersion, {1, 0, 0}, scratch},
            output, BodyLimit);
    }

    // Structural and version validation. The session must additionally enforce direction,
    // expected request, sequence, negotiated ordinal/profile and catalog semantics.
    [[nodiscard]] inline TResult<SMessageView>
    DecodeMessage(std::span<const std::byte> input) noexcept
    {
        const auto frame = boundary::DecodeFrame(input, BodyLimit);
        if (!frame)
            return std::unexpected(frame.error());
        if (frame->SemanticId != ProtocolIdentity ||
            frame->RepresentationId != boundary::BytesRepresentation ||
            !information::VersionsEqual(frame->SemanticVersion, ProtocolVersion) ||
            !information::VersionsEqual(frame->RepresentationVersion, {1, 0, 0}))
            return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
        if (frame->Payload.size() < EnvelopeSize)
            return detail::Invalid();
        const SMessageView message{
            static_cast<EMessage>(std::to_integer<std::uint8_t>(frame->Payload[0])),
            boundary::detail::ReadUnsigned(frame->Payload.subspan(1, 8)),
            frame->Payload.subspan(EnvelopeSize)};
        if (const auto checked = ValidateMessage(message); !checked)
            return std::unexpected(checked.error());
        return message;
    }
} // namespace ue::process::interaction
