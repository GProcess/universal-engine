#pragma once

#include <ue/boundary/Frame.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>
#include <span>
#include <string_view>
#include <vector>

namespace ue::interop
{
    inline constexpr std::size_t MaximumValueSize = 8192;
    inline constexpr std::size_t MaximumRecordCount = 128;
    inline constexpr std::size_t MaximumKeySize = 32;
    inline constexpr std::size_t MaximumBatchSize = 2 + MaximumRecordCount * (9 + MaximumKeySize);
    inline constexpr std::string_view KeyedUInt64Representation = "ue.interop.keyed_u64";

    enum class ERepresentation
    {
        Bytes,
        Utf8,
        KeyedUInt64
    };

    struct SExpectedValue
    {
        std::string_view SemanticId;
        SVersion SemanticVersion;
        ERepresentation Representation;
        SVersion RepresentationVersion;
    };

    struct SRecordView
    {
        std::string_view Key;
        std::uint64_t Value;
    };

    namespace detail
    {
        [[nodiscard]] inline std::unexpected<std::error_code> Invalid() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        [[nodiscard]] inline std::unexpected<std::error_code> TooLarge() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::message_size));
        }

        [[nodiscard]] constexpr bool EqualVersion(SVersion left, SVersion right) noexcept
        {
            return left.Major == right.Major && left.Minor == right.Minor &&
                   left.Patch == right.Patch;
        }

        [[nodiscard]] constexpr std::string_view RepresentationId(ERepresentation kind) noexcept
        {
            switch (kind)
            {
            case ERepresentation::Bytes:
                return boundary::BytesRepresentation;
            case ERepresentation::Utf8:
                return boundary::Utf8Representation;
            case ERepresentation::KeyedUInt64:
                return KeyedUInt64Representation;
            }
            return {};
        }

        [[nodiscard]] inline std::span<const std::byte> Bytes(std::string_view text) noexcept
        {
            return std::as_bytes(std::span{text.data(), text.size()});
        }

        [[nodiscard]] inline bool Overlaps(std::span<const std::byte> left,
                                           std::span<const std::byte> right) noexcept
        {
            if (left.empty() || right.empty())
            {
                return false;
            }
            const std::less<const std::byte*> less;
            return less(left.data(), right.data() + right.size()) &&
                   less(right.data(), left.data() + left.size());
        }

        [[nodiscard]] inline TResult<void> ValidateKey(std::span<const std::byte> key) noexcept
        {
            if (key.size() > MaximumKeySize)
            {
                return TooLarge();
            }
            if (key.empty() || !boundary::IsUtf8(key))
            {
                return Invalid();
            }
            return {};
        }
    } // namespace detail

    // Validate the entire batch before exposing any record views.
    [[nodiscard]] inline TResult<std::size_t>
    InspectRecords(std::span<const std::byte> payload) noexcept
    {
        if (payload.size() > MaximumValueSize)
        {
            return detail::TooLarge();
        }
        if (payload.size() < 2)
        {
            return detail::Invalid();
        }
        const auto count = std::to_integer<std::size_t>(payload[0]) * 256 +
                           std::to_integer<std::size_t>(payload[1]);
        if (count > MaximumRecordCount)
        {
            return detail::TooLarge();
        }
        auto remaining = payload.subspan(2);
        for (std::size_t index = 0; index < count; ++index)
        {
            if (remaining.empty())
            {
                return detail::Invalid();
            }
            const auto length = std::to_integer<std::size_t>(remaining[0]);
            if (length > MaximumKeySize)
            {
                return detail::TooLarge();
            }
            if (remaining.size() < 1 + length + 8)
            {
                return detail::Invalid();
            }
            if (const auto key = detail::ValidateKey(remaining.subspan(1, length)); !key)
            {
                return std::unexpected(key.error());
            }
            remaining = remaining.subspan(1 + length + 8);
        }
        if (!remaining.empty())
        {
            return detail::Invalid();
        }
        return count;
    }

    // Output borrows immutable payload storage. Failure changes no output entry.
    [[nodiscard]] inline TResult<std::size_t> DecodeRecords(std::span<const std::byte> payload,
                                                            std::span<SRecordView> output) noexcept
    {
        const auto count = InspectRecords(payload);
        if (!count)
        {
            return std::unexpected(count.error());
        }
        if (output.size() < *count)
        {
            return detail::TooLarge();
        }
        if (detail::Overlaps(payload, std::as_bytes(output)))
        {
            return detail::Invalid();
        }
        auto remaining = payload.subspan(2);
        for (std::size_t index = 0; index < *count; ++index)
        {
            const auto length = std::to_integer<std::size_t>(remaining[0]);
            const auto key = remaining.subspan(1, length);
            output[index] = {
                std::string_view{reinterpret_cast<const char*>(key.data()), key.size()},
                *boundary::DecodeUInt64(remaining.subspan(1 + length, 8))};
            remaining = remaining.subspan(1 + length + 8);
        }
        return *count;
    }

    [[nodiscard]] inline TResult<std::size_t>
    RecordPayloadSize(std::span<const SRecordView> records) noexcept
    {
        if (records.size() > MaximumRecordCount)
        {
            return detail::TooLarge();
        }
        std::size_t size = 2;
        for (const auto& record : records)
        {
            if (const auto key = detail::ValidateKey(detail::Bytes(record.Key)); !key)
            {
                return std::unexpected(key.error());
            }
            size += 9 + record.Key.size();
        }
        if (size > MaximumValueSize)
        {
            return detail::TooLarge();
        }
        return size;
    }

    // Preflight all keys, capacity and aliasing before touching caller output.
    [[nodiscard]] inline TResult<std::size_t> EncodeRecords(std::span<const SRecordView> records,
                                                            std::span<std::byte> output) noexcept
    {
        const auto size = RecordPayloadSize(records);
        if (!size)
        {
            return std::unexpected(size.error());
        }
        if (output.size() < *size)
        {
            return detail::TooLarge();
        }
        if (detail::Overlaps(std::as_bytes(records), output))
        {
            return detail::Invalid();
        }
        for (const auto& record : records)
        {
            if (detail::Overlaps(detail::Bytes(record.Key), output))
            {
                return detail::Invalid();
            }
        }
        output[0] = static_cast<std::byte>(records.size() / 256);
        output[1] = static_cast<std::byte>(records.size() % 256);
        auto remaining = output.subspan(2);
        for (const auto& record : records)
        {
            const auto key = detail::Bytes(record.Key);
            remaining[0] = static_cast<std::byte>(key.size());
            std::ranges::copy(key, remaining.begin() + 1);
            const auto value = boundary::EncodeUInt64(record.Value);
            std::ranges::copy(value, remaining.subspan(1 + key.size()).begin());
            remaining = remaining.subspan(9 + key.size());
        }
        return *size;
    }

    // The expected identity is selected by the caller, never inferred from input.
    [[nodiscard]] inline TResult<void> ValidateValue(const boundary::SFrameView& frame,
                                                     const SExpectedValue& expected) noexcept
    {
        const auto id = detail::RepresentationId(expected.Representation);
        if (id.empty() || frame.SemanticId != expected.SemanticId || frame.RepresentationId != id)
        {
            return detail::Invalid();
        }
        if (!detail::EqualVersion(frame.SemanticVersion, expected.SemanticVersion) ||
            !detail::EqualVersion(frame.RepresentationVersion, expected.RepresentationVersion) ||
            !detail::EqualVersion(expected.RepresentationVersion, {1, 0, 0}))
        {
            return std::unexpected(std::make_error_code(std::errc::protocol_not_supported));
        }
        if (frame.Payload.size() > MaximumValueSize)
        {
            return detail::TooLarge();
        }
        if (const auto size = boundary::EncodedSize(frame); !size)
        {
            return std::unexpected(size.error());
        }
        if (expected.Representation == ERepresentation::Utf8 && !boundary::IsUtf8(frame.Payload))
        {
            return detail::Invalid();
        }
        if (expected.Representation == ERepresentation::KeyedUInt64)
        {
            if (const auto count = InspectRecords(frame.Payload); !count)
            {
                return std::unexpected(count.error());
            }
        }
        return {};
    }

    [[nodiscard]] inline TResult<boundary::SFrameView>
    InspectValue(std::span<const std::byte> input, const SExpectedValue& expected) noexcept
    {
        constexpr auto bodyLimit =
            boundary::FrameMetadataSize + 2 * boundary::MaximumIdentitySize + MaximumValueSize;
        const auto frame = boundary::DecodeFrame(input, bodyLimit);
        if (!frame)
        {
            return std::unexpected(frame.error());
        }
        if (const auto valid = ValidateValue(*frame, expected); !valid)
        {
            return std::unexpected(valid.error());
        }
        return *frame;
    }

    [[nodiscard]] inline TResult<std::size_t> EncodeValue(const boundary::SFrameView& frame,
                                                          const SExpectedValue& expected,
                                                          std::span<std::byte> output) noexcept
    {
        if (const auto valid = ValidateValue(frame, expected); !valid)
        {
            return std::unexpected(valid.error());
        }
        if (detail::Overlaps(frame.Payload, output) ||
            detail::Overlaps(detail::Bytes(frame.SemanticId), output) ||
            detail::Overlaps(detail::Bytes(frame.RepresentationId), output) ||
            detail::Overlaps(std::as_bytes(std::span{&frame, 1}), output))
        {
            return detail::Invalid();
        }
        return boundary::EncodeFrame(frame, output);
    }

    // Own the complete validated wire value, including both identity strings.
    // Reacquire views with InspectValue after mutation or movement of the owner.
    [[nodiscard]] inline TResult<std::vector<std::byte>>
    CopyValue(const boundary::SFrameView& frame, const SExpectedValue& expected)
    {
        if (const auto valid = ValidateValue(frame, expected); !valid)
        {
            return std::unexpected(valid.error());
        }
        const auto size = boundary::EncodedSize(frame);
        if (!size)
        {
            return std::unexpected(size.error());
        }
        try
        {
            std::vector<std::byte> owned(*size);
            if (const auto encoded = boundary::EncodeFrame(frame, owned); !encoded)
            {
                return std::unexpected(encoded.error());
            }
            return owned;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::interop
