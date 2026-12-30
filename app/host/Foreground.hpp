#pragma once

#include "Environment.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <expected>
#include <mutex>

namespace ue::host
{
    enum class EForegroundState
    {
        Created,
        Starting,
        Ready,
        Draining,
        Stopping,
        Stopped,
        Failed
    };

    enum class EForegroundWork
    {
        Completed,
        Failed,
        Cancelled
    };

    enum class EForegroundRefusal
    {
        Closed,
        Busy
    };

    struct SForegroundSnapshot
    {
        EForegroundState State;
        bool Active;
    };

    // Private synchronous work boundary. The callback and context are borrowed
    // only for the call. Neither environment nor cancellation reference may escape.
    using TForegroundWork = EForegroundWork (*)(Environment&, const std::atomic_bool&, void*);
    using TForegroundResult = std::expected<EForegroundWork, EForegroundRefusal>;

    // Callers own their threads and must join all calls before destroying this
    // owner. No thread is created or detached here. Never wait for termination
    // from inside a work callback.
    class ForegroundHost final
    {
    public:
        explicit ForegroundHost(Configuration config = {}) : Config_(config)
        {
        }

        ForegroundHost(const ForegroundHost&) = delete;
        ForegroundHost& operator=(const ForegroundHost&) = delete;

        // The optional trusted probe runs after startup assembly for fault tests.
        [[nodiscard]] bool Start(TForegroundWork probe = nullptr, void* context = nullptr);
        [[nodiscard]] TForegroundResult Submit(TForegroundWork work = nullptr,
                                               void* context = nullptr);
        [[nodiscard]] bool RequestDrain();
        [[nodiscard]] bool RequestStop();
        [[nodiscard]] SForegroundSnapshot Snapshot() const;
        [[nodiscard]] bool WaitUntil(std::chrono::steady_clock::time_point deadline);

    private:
        [[nodiscard]] EForegroundWork Execute(TForegroundWork work, void* context) const;
        void CompleteIfQuiescent();

        const Configuration Config_;
        mutable std::mutex Mutex_;
        std::condition_variable Changed_;
        std::atomic_bool Cancel_{false};
        EForegroundState State_ = EForegroundState::Created;
        bool Active_ = false;
    };
} // namespace ue::host
