#pragma once

#include <ue/development/ToolResult.hpp>
#include <ue/foundation/Result.hpp>

#include <new>
#include <stdexcept>

namespace ue::development::detail
{
    template <typename Stream>
    [[nodiscard]] SToolStreamResult CopyToolStream(const Stream& stream)
    {
        const auto bytes = stream.Capture.Retained();
        SToolStreamResult result;
        if (!bytes.empty())
            result.Retained.assign(bytes.begin(), bytes.end());
        result.Observed = stream.Capture.Observed();
        result.CountSaturated = stream.Capture.CountSaturated();
        result.Truncated = stream.Capture.Truncated();
        result.Incomplete = stream.Incomplete || !stream.Eof;
        return result;
    }

    // Allocate and copy before releasing the native lease. Any error leaves
    // ownership and the captured data intact for an explicit later collection.
    template <typename Lease>
    [[nodiscard]] TResult<SToolResult> CollectToolResult(Lease& lease) noexcept
    {
        const auto* state = lease.Get();
        if (!state || !state->Created())
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        if (!state->CanRelease())
            return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
        try
        {
            SToolResult result;
            if (const auto code = state->ExitCode())
                result.ExitCode = static_cast<std::uint32_t>(*code);
            if constexpr (requires { state->Signal(); })
                result.Signal = state->Signal();
            result.StopCause = state->StopCause();
            result.LaunchError = state->LaunchError();
            result.StopError = state->StopError();
            result.ObservationError = state->ObservationError();
            result.MayHaveRun = state->MayHaveRun();
            result.CleanupExpired = state->CleanupExpired();
            if constexpr (requires { state->ExecStatusIncomplete(); })
                result.NativeStatusIncomplete = state->ExecStatusIncomplete();
            result.Stdout = CopyToolStream(state->Stdout());
            result.Stderr = CopyToolStream(state->Stderr());
            const auto released = lease.ReleaseCollected();
            if (!released)
                return std::unexpected(released.error());
            return result;
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const std::length_error&)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
    }
} // namespace ue::development::detail
