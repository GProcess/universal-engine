#include "LinuxToolOperation.hpp"

#if defined(__linux__)
#include <time.h>

namespace ue::development::detail
{
    namespace
    {
        void Remember(std::error_code& destination, std::error_code error) noexcept
        {
            if (!destination && error)
                destination = error;
        }
    } // namespace

    LinuxToolState::LinuxToolState(LinuxToolCgroup group, const SToolRequest& request)
        : Group_(std::move(group)), Stdout_(request.Stdout), Stderr_(request.Stderr),
          Deadline_(request.Deadline), CleanupWait_(request.CleanupWait)
    {
    }

    bool LinuxToolState::CanRelease() const noexcept
    {
        return ToolCollected(Created(), RootExited(), TreeEmpty(), Stdout_.Resolved(),
                             Stderr_.Resolved(), StatusResolved_);
    }

    void LinuxToolState::OnAbandon() noexcept
    {
        if (!CanRelease())
            Stop(ELinuxToolStop::Abandoned);
    }

    void LinuxToolState::RequestStop() noexcept
    {
        if (!CanRelease())
            Stop(ELinuxToolStop::Requested);
    }

    void LinuxToolState::Stop(ELinuxToolStop cause) noexcept
    {
        if (!Created())
            return;
        // The last status EOF can resolve every remaining obligation while
        // also reporting an exec failure. Preserve that first failure even
        // when there is no longer a tree to terminate.
        if (CanRelease())
        {
            if (cause == ELinuxToolStop::Failure && Stop_ == ELinuxToolStop::None)
                Stop_ = cause;
            return;
        }
        if (Stop_ == ELinuxToolStop::None)
        {
            Stop_ = cause;
            const auto now = execution::MonotonicClock::now();
            const auto deadline = execution::MakeDeadline(now, CleanupWait_);
            CleanupDeadline_ = deadline ? *deadline : now;
        }
        const auto stopped = Group_.Terminate();
        if (!stopped)
            Remember(StopError_, stopped.error());
    }

    void LinuxToolState::FailObservation(std::error_code error) noexcept
    {
        Remember(ObservationError_, error);
        if (Stop_ == ELinuxToolStop::None)
            Stop(ELinuxToolStop::Failure);
    }

    void LinuxToolState::ResolveIncomplete(SLinuxToolStream& stream,
                                           linux_tool::Descriptor& fd) noexcept
    {
        if (!stream.Eof)
            stream.Incomplete = true;
        fd.Reset();
    }

    void LinuxToolState::Drain(SLinuxToolStream& stream, linux_tool::Descriptor& fd) noexcept
    {
        if (stream.Resolved())
            return;
        std::array<std::byte, 4096> bytes{};
        const auto result = linux_tool::ReadChunk(fd, bytes);
        if (!result)
        {
            FailObservation(result.error());
            ResolveIncomplete(stream, fd);
            return;
        }
        if (result->State == linux_tool::EReadState::Eof)
        {
            stream.Eof = true;
            fd.Reset();
        }
        else if (result->State == linux_tool::EReadState::Bytes)
        {
            const auto observed = stream.Capture.Observe(std::span{bytes}.first(result->Size));
            if (observed == EOutputObservation::Exceeded && Stop_ == ELinuxToolStop::None)
                Stop(ELinuxToolStop::OutputLimit);
            else if (observed == EOutputObservation::Invalid)
            {
                FailObservation(std::make_error_code(std::errc::invalid_argument));
                ResolveIncomplete(stream, fd);
            }
        }
    }

    void LinuxToolState::DrainStatus() noexcept
    {
        if (StatusResolved_)
            return;
        std::array<std::byte, sizeof(int) + 1> bytes{};
        const auto result = linux_tool::ReadChunk(Child_.Status, bytes);
        if (!result || (result->State == linux_tool::EReadState::Bytes &&
                        !Status_.Append(std::span{bytes}.first(result->Size))))
        {
            FailObservation(result ? std::make_error_code(std::errc::io_error) : result.error());
            StatusIncomplete_ = true;
            StatusResolved_ = true;
            Child_.Status.Reset();
            return;
        }
        if (result->State != linux_tool::EReadState::Eof)
            return;
        StatusResolved_ = true;
        Child_.Status.Reset();
        const auto report = Status_.Finish();
        if (!report)
        {
            StatusIncomplete_ = true;
            FailObservation(report.error());
        }
        else if (*report)
        {
            Remember(LaunchError_, {**report, std::generic_category()});
            if (Stop_ == ELinuxToolStop::None)
                Stop(ELinuxToolStop::Failure);
        }
    }

    void LinuxToolState::Poll() noexcept
    {
        if (CanRelease())
            return;
        if (Stop_ == ELinuxToolStop::None &&
            execution::IsExpired(Deadline_, execution::MonotonicClock::now()))
            Stop(ELinuxToolStop::Deadline);
        DrainStatus();
        Drain(Stdout_, Child_.Stdout);
        Drain(Stderr_, Child_.Stderr);
        const auto root = Child_.Observe();
        if (!root)
            FailObservation(root.error());
        const auto empty = Group_.Empty();
        Tree_.Update(empty);
        if (!empty)
            FailObservation(empty.error());
        if (!CanRelease() &&
            execution::IsExpired(CleanupDeadline_, execution::MonotonicClock::now()))
        {
            CleanupExpired_ = true;
            if (RootExited() && TreeEmpty())
            {
                ResolveIncomplete(Stdout_, Child_.Stdout);
                ResolveIncomplete(Stderr_, Child_.Stderr);
                if (!StatusResolved_)
                {
                    StatusIncomplete_ = true;
                    StatusResolved_ = true;
                    Child_.Status.Reset();
                }
            }
        }
    }

    TResult<bool> LinuxToolState::WaitUntil(execution::Deadline waitDeadline) noexcept
    {
        if (waitDeadline == execution::Deadline::max())
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        for (;;)
        {
            Poll();
            if (CanRelease())
                return true;
            if (CleanupExpired_ ||
                execution::IsExpired(waitDeadline, execution::MonotonicClock::now()))
                return false;
            const struct timespec delay{0, 1000000};
            (void)::nanosleep(&delay, nullptr);
        }
    }

    TResult<void> LinuxToolState::Prepare() noexcept
    {
        return Child_.Prepare();
    }

    void LinuxToolState::Create(const linux_tool::Invocation& inputs,
                                SLinuxCgroupPolicy policy) noexcept
    {
        const auto created = Child_.Create(Group_, inputs, Deadline_, policy);
        if (!created)
        {
            LaunchError_ = created.error();
            if (Created())
                Stop(ELinuxToolStop::Failure);
        }
    }

    TResult<LinuxToolRecovery::Lease> StartLinuxTool(PreparedToolRequest prepared,
                                                     const Workspace& workspace,
                                                     SNativeToolPolicy policy,
                                                     const SLinuxCgroupProvision& provision,
                                                     LinuxToolRecovery& recovery) noexcept
    {
        try
        {
            const auto* request = prepared.View();
            if (!request)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            if (recovery.Occupied())
                return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
            auto group = LinuxToolCgroup::Open(provision.Path, provision.Identity,
                                               request->ProcessLimit, provision.Policy);
            if (!group)
                return std::unexpected(group.error());
            const linux_tool::Invocation inputs{*request};
            auto state = std::make_unique<LinuxToolState>(std::move(*group), *request);
            auto lease = recovery.Reserve(std::move(state));
            if (!lease)
                return std::unexpected(lease.error());
            auto& owner = *lease->Get();
            const auto ready = owner.Prepare();
            if (!ready)
                return std::unexpected(ready.error());
            const auto admitted = ConsumeNativeTool(std::move(prepared), workspace, policy);
            if (!admitted)
                return std::unexpected(admitted.error());
            owner.Create(inputs, provision.Policy);
            if (!owner.Created())
                return std::unexpected(owner.LaunchError());
            return std::move(*lease);
        }
        catch (const std::bad_alloc&)
        {
            return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
        }
        catch (const std::system_error& error)
        {
            return std::unexpected(error.code());
        }
        catch (const std::length_error&)
        {
            return std::unexpected(std::make_error_code(std::errc::value_too_large));
        }
    }
} // namespace ue::development::detail
#endif
