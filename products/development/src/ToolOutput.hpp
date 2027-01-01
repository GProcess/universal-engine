#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

namespace ue::development::detail
{
    inline constexpr std::size_t MaximumRetainedOutput = 1024 * 1024;
    inline constexpr std::size_t MaximumObservedOutput = 16 * 1024 * 1024;

    enum class EOutputObservation
    {
        WithinBudget,
        Exceeded,
        Invalid
    };

    // Internal, externally serialized stream accounting. The owner provisions
    // storage before launch and keeps it alive at a stable address. No native
    // reads, allocation, logging or cleanup occur here.
    class OutputCapture final
    {
    public:
        OutputCapture(std::span<std::byte> storage, std::size_t observedBudget) noexcept
            : Storage_(storage), Budget_(observedBudget)
        {
        }
        OutputCapture(const OutputCapture&) = delete;
        OutputCapture& operator=(const OutputCapture&) = delete;

        [[nodiscard]] bool Valid() const noexcept
        {
            return Storage_.size() <= MaximumRetainedOutput && Storage_.size() <= Budget_ &&
                   Budget_ <= MaximumObservedOutput;
        }

        [[nodiscard]] EOutputObservation Observe(std::span<const std::byte> bytes) noexcept
        {
            if (!Valid())
                return EOutputObservation::Invalid;
            const auto count = std::min(bytes.size(), Storage_.size() - Retained_);
            if (count != 0)
                std::memmove(Storage_.data() + Retained_, bytes.data(), count);
            Retained_ += count;
            if (bytes.size() > std::numeric_limits<std::uint64_t>::max() - Observed_)
            {
                Observed_ = std::numeric_limits<std::uint64_t>::max();
                CountSaturated_ = true;
            }
            else
                Observed_ += bytes.size();
            return Observed_ > Budget_ ? EOutputObservation::Exceeded
                                       : EOutputObservation::WithinBudget;
        }

        [[nodiscard]] std::span<const std::byte> Retained() const& noexcept
        {
            return Storage_.first(Retained_);
        }
        std::span<const std::byte> Retained() const&& = delete;

        [[nodiscard]] std::uint64_t Observed() const noexcept
        {
            return Observed_;
        }
        [[nodiscard]] bool CountSaturated() const noexcept
        {
            return CountSaturated_;
        }
        [[nodiscard]] bool Truncated() const noexcept
        {
            return Observed_ > Retained_;
        }

    private:
        std::span<std::byte> Storage_;
        std::size_t Budget_;
        std::size_t Retained_ = 0;
        std::uint64_t Observed_ = 0;
        bool CountSaturated_ = false;
    };
} // namespace ue::development::detail
