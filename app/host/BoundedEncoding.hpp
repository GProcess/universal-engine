#pragma once

#include "../../src/interop/BoundedExchange.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace ue::host
{
    inline constexpr std::size_t MaximumBoundedFrameText =
        4 * ((interop::MaximumFrameSize + 2) / 3);
    inline constexpr std::size_t MaximumBoundedOutcomeBytes = 16 * 1024;
    inline constexpr std::size_t MaximumBoundedOperations = 64;
    inline constexpr std::size_t MaximumBoundedTraffic = 1024 * 1024;

    static_assert(interop::MaximumFrameSize == 8742);
    static_assert(MaximumBoundedFrameText == 11656);
    static_assert(MaximumBoundedFrameText < MaximumBoundedOutcomeBytes);

    namespace detail
    {
        inline constexpr std::string_view Base64Alphabet =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        [[nodiscard]] inline unsigned Base64Digit(char value) noexcept
        {
            const auto index = Base64Alphabet.find(value);
            return index == Base64Alphabet.npos ? 64U : static_cast<unsigned>(index);
        }
    } // namespace detail

    // Only the textual envelope is checked here. Callers must also decode
    // and validate the complete UEBF frame against its selected association.
    // Refusal leaves destination storage unchanged. No allocation or overlap.
    [[nodiscard]] inline TResult<std::size_t>
    DecodeBoundedFrameText(std::string_view input, std::span<std::byte> output) noexcept
    {
        if (input.size() > MaximumBoundedFrameText)
            return interop::detail::TooLarge();
        if (input.empty() || input.size() % 4 != 0)
            return interop::detail::Invalid();

        const std::size_t padding =
            input.back() == '=' ? (input[input.size() - 2] == '=' ? 2 : 1) : 0;
        const auto digits = input.size() - padding;
        for (std::size_t index = 0; index < digits; ++index)
            if (detail::Base64Digit(input[index]) == 64)
                return interop::detail::Invalid();

        const auto last = detail::Base64Digit(input[digits - 1]);
        if ((padding == 1 && (last & 3U) != 0) || (padding == 2 && (last & 15U) != 0))
            return interop::detail::Invalid();

        const auto size = input.size() / 4 * 3 - padding;
        if (size > interop::MaximumFrameSize || size > output.size())
            return interop::detail::TooLarge();
        if (interop::detail::Overlaps(interop::detail::Bytes(input), output))
            return interop::detail::Invalid();

        std::size_t written = 0;
        for (std::size_t index = 0; index < input.size(); index += 4)
        {
            const auto a = detail::Base64Digit(input[index]);
            const auto b = detail::Base64Digit(input[index + 1]);
            const auto c = index + 2 < digits ? detail::Base64Digit(input[index + 2]) : 0U;
            const auto d = index + 3 < digits ? detail::Base64Digit(input[index + 3]) : 0U;
            output[written++] = static_cast<std::byte>((a << 2U) | (b >> 4U));
            if (written < size)
                output[written++] = static_cast<std::byte>(((b << 4U) | (c >> 2U)) & 255U);
            if (written < size)
                output[written++] = static_cast<std::byte>(((c << 6U) | d) & 255U);
        }
        return written;
    }

    [[nodiscard]] inline TResult<std::size_t>
    EncodeBoundedFrameText(std::span<const std::byte> input, std::span<char> output) noexcept
    {
        if (input.empty())
            return interop::detail::Invalid();
        if (input.size() > interop::MaximumFrameSize)
            return interop::detail::TooLarge();
        const auto size = 4 * ((input.size() + 2) / 3);
        if (size > output.size())
            return interop::detail::TooLarge();
        if (interop::detail::Overlaps(input, std::as_bytes(output)))
            return interop::detail::Invalid();

        std::size_t written = 0;
        for (std::size_t index = 0; index < input.size(); index += 3)
        {
            const auto remaining = input.size() - index;
            const auto a = std::to_integer<unsigned>(input[index]);
            const auto b = remaining > 1 ? std::to_integer<unsigned>(input[index + 1]) : 0U;
            const auto c = remaining > 2 ? std::to_integer<unsigned>(input[index + 2]) : 0U;
            const auto alphabet = detail::Base64Alphabet;
            output[written++] = alphabet[a >> 2U];
            output[written++] = alphabet[((a & 3U) << 4U) | (b >> 4U)];
            output[written++] = remaining > 1 ? alphabet[((b & 15U) << 2U) | (c >> 6U)] : '=';
            output[written++] = remaining > 2 ? alphabet[c & 63U] : '=';
        }
        return written;
    }

    // One charge per expanded route or adapter, including repeated uses.
    // Use independent instances for conservative preflight and actual traffic.
    class BoundedTraffic final
    {
    public:
        [[nodiscard]] bool Charge(std::size_t input, std::size_t output) noexcept
        {
            if (input == 0 || output == 0 || input > interop::MaximumFrameSize ||
                output > interop::MaximumFrameSize || Operations_ == MaximumBoundedOperations ||
                input > MaximumBoundedTraffic - Bytes_ ||
                output > MaximumBoundedTraffic - Bytes_ - input)
                return false;

            ++Operations_;
            Bytes_ += input + output;
            return true;
        }

        [[nodiscard]] std::size_t Operations() const noexcept
        {
            return Operations_;
        }

        [[nodiscard]] std::size_t Bytes() const noexcept
        {
            return Bytes_;
        }

    private:
        std::size_t Operations_ = 0;
        std::size_t Bytes_ = 0;
    };
} // namespace ue::host
