#pragma once

#include "LinuxToolLaunch.hpp"
#include "ToolCompletion.hpp"
#include "ToolNativeAdmission.hpp"
#include "ToolRecoverySlot.hpp"
#include <ue/development/ToolResult.hpp>

#if defined(__linux__)
namespace ue::development::detail
{
    using ELinuxToolStop = EToolStopCause;

    namespace linux_tool
    {
        enum class EReadState
        {
            Pending,
            Bytes,
            Eof
        };
        struct SReadChunk
        {
            EReadState State;
            std::size_t Size = 0;
        };

        // Single nonblocking native read, never spin on an interrupted call.
        [[nodiscard]] inline TResult<SReadChunk> ReadChunk(const Descriptor& fd,
                                                           std::span<std::byte> bytes) noexcept
        {
            if (!fd.Valid() || bytes.empty())
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto count = ::read(fd.Get(), bytes.data(), bytes.size());
            if (count < 0)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                    return SReadChunk{EReadState::Pending};
                return std::unexpected(NativeError());
            }
            if (count == 0)
                return SReadChunk{EReadState::Eof};
            return SReadChunk{EReadState::Bytes, static_cast<std::size_t>(count)};
        }

        // Child setup reports one native errno, or closes the CLOEXEC pipe.
        // EOF without a report is not proof that execve succeeded.
        class ExecReport final
        {
        public:
            [[nodiscard]] bool Append(std::span<const std::byte> bytes) noexcept
            {
                if (bytes.size() > Bytes_.size() - Size_)
                    return false;
                if (!bytes.empty())
                    std::memcpy(Bytes_.data() + Size_, bytes.data(), bytes.size());
                Size_ += bytes.size();
                return true;
            }
            [[nodiscard]] TResult<std::optional<int>> Finish() const noexcept
            {
                if (Size_ == 0)
                    return std::optional<int>{};
                if (Size_ != Bytes_.size())
                    return std::unexpected(std::make_error_code(std::errc::io_error));
                int value = 0;
                std::memcpy(&value, Bytes_.data(), sizeof(value));
                if (value <= 0)
                    return std::unexpected(std::make_error_code(std::errc::io_error));
                return std::optional<int>{value};
            }

        private:
            std::array<std::byte, sizeof(int)> Bytes_{};
            std::size_t Size_ = 0;
        };
    } // namespace linux_tool

    struct SLinuxToolStream
    {
        explicit SLinuxToolStream(SStreamLimits limits)
            : Storage(limits.Retain), Capture(Storage, limits.Observe)
        {
        }
        std::vector<std::byte> Storage;
        OutputCapture Capture;
        bool Eof = false;
        bool Incomplete = false;
        [[nodiscard]] bool Resolved() const noexcept
        {
            return Eof || Incomplete;
        }
    };

    struct SLinuxCgroupProvision
    {
        std::filesystem::path Path;
        LinuxCgroupIdentity Identity{};
        SLinuxCgroupPolicy Policy;
    };

    // Host-owned stable state; the host must drive servicing and recovery.
    // The provisioned cgroup must remain exclusively owned until collection.
    class LinuxToolState final
    {
    public:
        LinuxToolState(LinuxToolCgroup group, const SToolRequest& request);
        LinuxToolState(const LinuxToolState&) = delete;
        LinuxToolState& operator=(const LinuxToolState&) = delete;
        [[nodiscard]] bool CanRelease() const noexcept;
        void OnAbandon() noexcept;
        void RequestStop() noexcept;
        void Poll() noexcept;
        [[nodiscard]] TResult<bool> WaitUntil(execution::Deadline waitDeadline) noexcept;
        [[nodiscard]] bool Created() const noexcept
        {
            return Child_.Created();
        }
        [[nodiscard]] bool MayHaveRun() const noexcept
        {
            return Child_.MayHaveRun();
        }
        [[nodiscard]] bool RootExited() const noexcept
        {
            return Child_.Reaped();
        }
        [[nodiscard]] bool TreeEmpty() const noexcept
        {
            return Tree_.Empty();
        }
        [[nodiscard]] bool CleanupExpired() const noexcept
        {
            return CleanupExpired_;
        }
        [[nodiscard]] std::optional<int> ExitCode() const noexcept
        {
            return Child_.ExitCode();
        }
        [[nodiscard]] std::optional<int> Signal() const noexcept
        {
            return Child_.Signal();
        }
        [[nodiscard]] ELinuxToolStop StopCause() const noexcept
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
        [[nodiscard]] bool ExecStatusIncomplete() const noexcept
        {
            return StatusIncomplete_;
        }
        [[nodiscard]] const SLinuxToolStream& Stdout() const& noexcept
        {
            return Stdout_;
        }
        [[nodiscard]] const SLinuxToolStream& Stderr() const& noexcept
        {
            return Stderr_;
        }
        [[nodiscard]] TResult<void> Prepare() noexcept;
        // Call after concrete native admission, with the original immutable inputs.
        void Create(const linux_tool::Invocation& inputs, SLinuxCgroupPolicy policy) noexcept;

    private:
        void Stop(ELinuxToolStop cause) noexcept;
        void FailObservation(std::error_code error) noexcept;
        void Drain(SLinuxToolStream& stream, linux_tool::Descriptor& fd) noexcept;
        void DrainStatus() noexcept;
        void ResolveIncomplete(SLinuxToolStream& stream, linux_tool::Descriptor& fd) noexcept;

        LinuxToolCgroup Group_;
        linux_tool::Child Child_;
        SLinuxToolStream Stdout_;
        SLinuxToolStream Stderr_;
        linux_tool::ExecReport Status_;
        execution::Deadline Deadline_;
        execution::MonotonicDuration CleanupWait_;
        execution::OptionalDeadline CleanupDeadline_;
        std::error_code LaunchError_;
        std::error_code StopError_;
        std::error_code ObservationError_;
        ELinuxToolStop Stop_ = ELinuxToolStop::None;
        ToolTreeObservation Tree_;
        bool StatusResolved_ = false;
        bool StatusIncomplete_ = false;
        bool CleanupExpired_ = false;
    };

    using LinuxToolRecovery = ToolRecoverySlot<LinuxToolState>;

    // No implicit cgroup provisioning, elevation, migration or weaker fallback.
    // A positive platform proof of migration prevention is still required.
    [[nodiscard]] TResult<LinuxToolRecovery::Lease>
    StartLinuxTool(PreparedToolRequest prepared, const Workspace& workspace,
                   SNativeToolPolicy policy, const SLinuxCgroupProvision& provision,
                   LinuxToolRecovery& recovery) noexcept;
} // namespace ue::development::detail
#endif
