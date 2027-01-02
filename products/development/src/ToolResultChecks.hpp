#pragma once

#include <ue/development/ToolRequest.hpp>
#include <ue/development/ToolResult.hpp>

namespace ue::development::detail
{
    // Only for adapters requiring a zero exit and complete bounded captures.
    // Keep the original result, including errors and possible effects.
    [[nodiscard]] inline bool CompleteToolSuccess(const SToolResult& result) noexcept
    {
        const auto complete = [](const SToolStreamResult& stream)
        {
            return !stream.Incomplete && !stream.CountSaturated && !stream.Truncated &&
                   stream.Retained.size() <= MaximumRetainedOutput &&
                   stream.Observed == stream.Retained.size();
        };
        return result.MayHaveRun && result.ExitCode == 0U && !result.Signal &&
               result.StopCause == EToolStopCause::None && !result.LaunchError &&
               !result.ObservationError && !result.StopError && !result.CleanupExpired &&
               !result.NativeStatusIncomplete && complete(result.Stdout) && complete(result.Stderr);
    }
} // namespace ue::development::detail
