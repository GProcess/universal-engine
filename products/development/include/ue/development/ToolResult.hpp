#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <system_error>
#include <vector>

namespace ue::development
{
    enum class EToolStopCause
    {
        None,
        Requested,
        Deadline,
        OutputLimit,
        Failure,
        Abandoned
    };

    // Owned untrusted bytes, not diagnostic text. Truncation and incomplete
    // capture are independent; either prevents treating this as full output.
    struct SToolStreamResult
    {
        std::vector<std::byte> Retained;
        std::uint64_t Observed = 0;
        bool CountSaturated = false;
        bool Truncated = false;
        bool Incomplete = false;
    };

    // A collected native operation is not necessarily a successful execution.
    // Possible effects remain explicit even when launch or cleanup fails.
    struct SToolResult
    {
        std::optional<std::uint32_t> ExitCode;
        std::optional<int> Signal;
        EToolStopCause StopCause = EToolStopCause::None;
        std::error_code LaunchError;
        std::error_code StopError;
        std::error_code ObservationError;
        bool MayHaveRun = false;
        bool CleanupExpired = false;
        // On Linux an absent setup error does not prove that exec succeeded.
        bool NativeStatusIncomplete = false;
        SToolStreamResult Stdout;
        SToolStreamResult Stderr;
    };
} // namespace ue::development
