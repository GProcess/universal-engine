#pragma once

#include <ue/foundation/Result.hpp>

#include <chrono>
#include <concepts>
#include <expected>
#include <optional>
#include <system_error>

namespace ue::execution
{
    using MonotonicClock = std::chrono::steady_clock;
    using MonotonicDuration = MonotonicClock::duration;
    using Deadline = MonotonicClock::time_point;
    using OptionalDeadline = std::optional<Deadline>;

    // Accept exact native types: unit conversion must be performed safely
    // by the caller before entering this contract.
    template <std::same_as<Deadline> TInstant, std::same_as<MonotonicDuration> TDuration>
    [[nodiscard]] TResult<Deadline> MakeDeadline(TInstant reference, TDuration duration) noexcept
    {
        if (!(duration >= MonotonicDuration::zero()))
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        // Subtract a nonnegative native duration from max, rather than
        // subtracting an arbitrary reference from max (which could overflow).
        if (reference > Deadline::max() - duration)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }

        return reference + duration;
    }

    [[nodiscard]] constexpr bool IsExpired(Deadline deadline, Deadline now) noexcept
    {
        return now >= deadline;
    }

    // Absence is explicit; even the maximum time point is a real deadline.
    [[nodiscard]] constexpr bool IsExpired(const OptionalDeadline& deadline, Deadline now) noexcept
    {
        return deadline && IsExpired(*deadline, now);
    }
} // namespace ue::execution
