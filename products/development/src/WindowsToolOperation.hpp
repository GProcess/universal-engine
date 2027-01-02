#pragma once

#include "ToolCompletion.hpp"
#include "ToolNativeAdmission.hpp"
#include "ToolRecoverySlot.hpp"
#include "WindowsToolJob.hpp"
#include <ue/development/ToolResult.hpp>

#if defined(_WIN32)
namespace ue::development::detail
{
    using EWindowsToolStop = EToolStopCause;

    // Internal native resources. No handle export outside the supervisor.
    class WindowsToolHandle final
    {
    public:
        WindowsToolHandle() = default;
        WindowsToolHandle(const WindowsToolHandle&) = delete;
        WindowsToolHandle& operator=(const WindowsToolHandle&) = delete;
        ~WindowsToolHandle();
        [[nodiscard]] HANDLE Get() const noexcept
        {
            return Value_;
        }
        [[nodiscard]] bool Valid() const noexcept
        {
            return Value_ && Value_ != INVALID_HANDLE_VALUE;
        }
        void Adopt(HANDLE value) noexcept;
        [[nodiscard]] std::error_code Close() noexcept;

    private:
        HANDLE Value_ = nullptr;
    };

    struct SWindowsToolStream
    {
        explicit SWindowsToolStream(SStreamLimits limits)
            : Storage(limits.Retain), Capture(Storage, limits.Observe)
        {
        }
        std::vector<std::byte> Storage;
        OutputCapture Capture;
        WindowsToolHandle Reader;
        bool Eof = false;
        bool Incomplete = false;
        [[nodiscard]] bool Resolved() const noexcept
        {
            return (Eof || Incomplete) && !Reader.Valid();
        }
    };

    // This state is allocated and owned by the host before native creation.
    // The host serializes launch, collection and recovery, including all
    // other inheritable-handle creation in the same process.
    class WindowsToolState final
    {
    public:
        WindowsToolState(WindowsToolJob job, const SToolRequest& request);
        WindowsToolState(const WindowsToolState&) = delete;
        WindowsToolState& operator=(const WindowsToolState&) = delete;

        [[nodiscard]] bool CanRelease() const noexcept;
        void OnAbandon() noexcept;
        void RequestStop() noexcept;
        void Poll() noexcept;
        // False is a wait timeout or exhausted cleanup budget, not collection.
        [[nodiscard]] TResult<bool> WaitUntil(execution::Deadline waitDeadline) noexcept;

        [[nodiscard]] bool Created() const noexcept
        {
            return Created_;
        }
        [[nodiscard]] bool MayHaveRun() const noexcept
        {
            return MayHaveRun_;
        }
        [[nodiscard]] bool RootExited() const noexcept
        {
            return RootExited_;
        }
        [[nodiscard]] bool TreeEmpty() const noexcept
        {
            return Tree_.Empty();
        }
        [[nodiscard]] bool CleanupExpired() const noexcept
        {
            return CleanupExpired_;
        }
        [[nodiscard]] std::optional<std::uint32_t> ExitCode() const noexcept
        {
            return Exit_;
        }
        [[nodiscard]] EWindowsToolStop StopCause() const noexcept
        {
            return Stop_;
        }
        [[nodiscard]] std::error_code LaunchError() const noexcept
        {
            return LaunchError_;
        }
        [[nodiscard]] std::error_code StopError() const noexcept
        {
            return StopError_;
        }
        [[nodiscard]] std::error_code ObservationError() const noexcept
        {
            return ObservationError_;
        }
        [[nodiscard]] const SWindowsToolStream& Stdout() const& noexcept
        {
            return Stdout_;
        }
        [[nodiscard]] const SWindowsToolStream& Stderr() const& noexcept
        {
            return Stderr_;
        }

        // Called only by the internal launch adapter, with prebuilt inputs and
        // live native admission. All subsequent errors are retained in state.
        void Create(const SToolRequest& request, std::wstring& command, std::wstring& environment,
                    STARTUPINFOEXW& startup, WindowsToolHandle& input, WindowsToolHandle& out,
                    WindowsToolHandle& err) noexcept;
        WindowsToolJob& Job() noexcept
        {
            return Job_;
        }
        WindowsToolHandle& StdoutReader() noexcept
        {
            return Stdout_.Reader;
        }
        WindowsToolHandle& StderrReader() noexcept
        {
            return Stderr_.Reader;
        }

    private:
        void Stop(EWindowsToolStop cause) noexcept;
        void FailObservation(std::error_code error) noexcept;
        void Drain(SWindowsToolStream& stream) noexcept;
        void ResolveIncomplete(SWindowsToolStream& stream) noexcept;
        void ObserveRoot() noexcept;
        void ObserveTree() noexcept;

        WindowsToolJob Job_;
        WindowsToolHandle Root_;
        WindowsToolHandle Thread_;
        SWindowsToolStream Stdout_;
        SWindowsToolStream Stderr_;
        execution::Deadline Deadline_;
        execution::MonotonicDuration CleanupWait_;
        execution::OptionalDeadline CleanupDeadline_;
        std::optional<std::uint32_t> Exit_;
        std::error_code LaunchError_;
        std::error_code StopError_;
        std::error_code ObservationError_;
        EWindowsToolStop Stop_ = EWindowsToolStop::None;
        bool Created_ = false;
        bool VerifiedMember_ = false;
        bool MayHaveRun_ = false;
        bool RootExited_ = false;
        ToolTreeObservation Tree_;
        bool CleanupExpired_ = false;
    };

    using WindowsToolRecovery = ToolRecoverySlot<WindowsToolState>;

    // On precreation refusal return an error. On creation success always
    // return the lease, including postcreation failure: inspect its receipt
    // and retain/recover ownership until root, tree and streams are settled.
    [[nodiscard]] TResult<WindowsToolRecovery::Lease>
    StartWindowsTool(PreparedToolRequest prepared, const Workspace& workspace,
                     SNativeToolPolicy policy, WindowsToolRecovery& recovery) noexcept;
} // namespace ue::development::detail
#endif
