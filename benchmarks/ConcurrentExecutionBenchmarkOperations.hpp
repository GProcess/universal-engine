#pragma once

#include <ue/execution/ConditionWait.hpp>
#include <ue/execution/ExecutionWorker.hpp>

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

namespace ue::benchmarks
{
    enum class EConcurrentPhase
    {
        Start,
        Join,
        Request,
        Lifetime,
        Ready,
        Canceled,
        Expired
    };

    struct SConcurrentState
    {
        std::optional<std::jthread> Standard;
        std::optional<execution::ExecutionWorker> Native;
        std::mutex Mutex;
        std::condition_variable_any Condition;
        std::stop_token Token;
        execution::OptionalDeadline Deadline;
    };

    void PrepareStandardConcurrent(EConcurrentPhase phase, SConcurrentState& state);
    void PrepareNativeConcurrent(EConcurrentPhase phase, SConcurrentState& state);
    [[nodiscard]] std::uint64_t RunStandardConcurrent(EConcurrentPhase phase,
                                                      SConcurrentState& state);
    [[nodiscard]] std::uint64_t RunNativeConcurrent(EConcurrentPhase phase,
                                                    SConcurrentState& state);
} // namespace ue::benchmarks
