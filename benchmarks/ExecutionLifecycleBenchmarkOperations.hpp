#pragma once

#include <cstdint>
#include <span>

namespace ue::benchmarks
{
    enum class ELifecycleOperation
    {
        Accept,
        Reject,
        MarkPending,
        Start,
        Terminate
    };

    using TLifecycleSequence = std::span<const ELifecycleOperation>;
    using TRunLifecycle = std::uint64_t (*)(TLifecycleSequence) noexcept;

    [[nodiscard]] std::uint64_t RunNativeLifecycle(TLifecycleSequence operations) noexcept;
    [[nodiscard]] std::uint64_t RunTrackedLifecycle(TLifecycleSequence operations) noexcept;
} // namespace ue::benchmarks
