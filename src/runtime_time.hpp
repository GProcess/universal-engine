#pragma once

#include <chrono>
#include <optional>
#include <ratio>

namespace universal::runtime_detail {

using Clock = std::chrono::steady_clock;

Clock::time_point now() noexcept;

// Divide first for clocks whose tick does not divide a millisecond exactly.
constexpr std::optional<Clock::duration> budget_for(std::chrono::milliseconds timeout) {
    using Scale = std::ratio_divide<std::milli, Clock::period>;
    const auto count = timeout.count();
    if (count <= 0 || count % Scale::den != 0 ||
        count / Scale::den > Clock::duration::max().count() / Scale::num) {
        return std::nullopt;
    }
    return Clock::duration{static_cast<Clock::rep>(count / Scale::den * Scale::num)};
}

constexpr Clock::time_point deadline_at(Clock::time_point now, Clock::duration budget) {
    const auto limit = Clock::time_point::max();
    return now > limit - budget ? limit : now + budget;
}

} // namespace universal::runtime_detail
