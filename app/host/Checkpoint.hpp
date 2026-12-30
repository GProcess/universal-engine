#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>

namespace ue::host
{
    enum class ECheckpointAction
    {
        Initialize,
        Inspect,
        Resume
    };

    enum class ECheckpointError
    {
        Refused,
        Unconfirmed
    };

    struct SCheckpoint
    {
        std::uint32_t Schema;
        std::uint32_t Next;
        std::uint32_t Generation;
    };

    inline constexpr std::uint32_t CheckCount = 8;
    using TCheckpointResult = std::expected<SCheckpoint, ECheckpointError>;

    // Private synchronous observation points for interruption tests. No callbacks
    // are installed by the application. Returning false simulates an I/O failure.
    enum class ECheckpointBoundary
    {
        Locked,
        Validated,
        Completed,
        Created,
        Written,
        Flushed,
        Replaced,
        Synchronized,
        Verified
    };
    using TCheckpointProbe = bool (*)(ECheckpointBoundary);

    [[nodiscard]] TCheckpointResult RunCheckpoint(ECheckpointAction action,
                                                  const std::filesystem::path& directory,
                                                  std::uint32_t expectedGeneration = 0,
                                                  TCheckpointProbe probe = nullptr) noexcept;
} // namespace ue::host
