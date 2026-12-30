#include "Foreground.hpp"

namespace ue::host
{
    EForegroundWork ForegroundHost::Execute(TForegroundWork work, void* context) const
    {
        Environment environment{Config_};
        if (!environment.Start())
            return EForegroundWork::Failed;

        auto result = EForegroundWork::Failed;
        try
        {
            if (environment.CheckContributionCapacity(0))
            {
                if (Cancel_.load())
                    result = EForegroundWork::Cancelled;
                else
                    result = work ? work(environment, Cancel_, context) : EForegroundWork::Completed;
            }
        }
        catch (...)
        {
            result = EForegroundWork::Failed;
        }

        if (!environment.Stop())
            return EForegroundWork::Failed;
        return result;
    }

    bool ForegroundHost::Start(TForegroundWork probe, void* context)
    {
        {
            const std::lock_guard lock{Mutex_};
            if (State_ != EForegroundState::Created)
                return false;
            State_ = EForegroundState::Starting;
        }

        // All startup resources are gone before readiness or failure is published.
        const bool succeeded = Execute(probe, context) == EForegroundWork::Completed;
        {
            const std::lock_guard lock{Mutex_};
            State_ = succeeded ? EForegroundState::Ready : EForegroundState::Failed;
        }
        Changed_.notify_all();
        return succeeded;
    }

    TForegroundResult ForegroundHost::Submit(TForegroundWork work, void* context)
    {
        {
            const std::lock_guard lock{Mutex_};
            if (State_ != EForegroundState::Ready)
                return std::unexpected(EForegroundRefusal::Closed);
            if (Active_)
                return std::unexpected(EForegroundRefusal::Busy);
            Active_ = true;
        }

        // No lock or caller-owned borrow survives beyond synchronous execution.
        // Execute destroys the per-request environment before releasing admission.
        const auto result = Execute(work, context);
        {
            const std::lock_guard lock{Mutex_};
            Active_ = false;
            CompleteIfQuiescent();
        }
        Changed_.notify_all();
        return result;
    }

    void ForegroundHost::CompleteIfQuiescent()
    {
        if (!Active_ &&
            (State_ == EForegroundState::Draining || State_ == EForegroundState::Stopping))
            State_ = EForegroundState::Stopped;
    }

    bool ForegroundHost::RequestDrain()
    {
        {
            const std::lock_guard lock{Mutex_};
            if (State_ == EForegroundState::Ready)
                State_ = EForegroundState::Draining;
            else if (State_ != EForegroundState::Draining && State_ != EForegroundState::Stopping &&
                     State_ != EForegroundState::Stopped)
                return false;
            CompleteIfQuiescent();
        }
        Changed_.notify_all();
        return true;
    }

    bool ForegroundHost::RequestStop()
    {
        {
            const std::lock_guard lock{Mutex_};
            if (State_ == EForegroundState::Stopped)
                return true;
            if (State_ != EForegroundState::Ready && State_ != EForegroundState::Draining &&
                State_ != EForegroundState::Stopping)
                return false;
            State_ = EForegroundState::Stopping;
            Cancel_.store(true);
            CompleteIfQuiescent();
        }
        Changed_.notify_all();
        return true;
    }

    SForegroundSnapshot ForegroundHost::Snapshot() const
    {
        const std::lock_guard lock{Mutex_};
        return {State_, Active_};
    }

    bool ForegroundHost::WaitUntil(std::chrono::steady_clock::time_point deadline)
    {
        std::unique_lock lock{Mutex_};
        return Changed_.wait_until(lock, deadline,
                                   [this]
                                   {
                                       return State_ == EForegroundState::Stopped ||
                                              State_ == EForegroundState::Failed;
                                   });
    }
} // namespace ue::host
