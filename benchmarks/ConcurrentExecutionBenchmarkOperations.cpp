#include "ConcurrentExecutionBenchmarkOperations.hpp"

#include <stdexcept>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    namespace
    {
        void Work(std::stop_token) noexcept
        {
        }

        execution::ExecutionWorker StartNative()
        {
            auto worker = execution::ExecutionWorker::Start(Work);
            if (!worker)
            {
                throw std::runtime_error("Worker launch failed");
            }
            return std::move(*worker);
        }

        void PrepareWait(EConcurrentPhase phase, SConcurrentState& state)
        {
            if (phase == EConcurrentPhase::Canceled)
            {
                std::stop_source source;
                state.Token = source.get_token();
                if (!source.request_stop())
                {
                    throw std::runtime_error("Stop setup failed");
                }
            }
            if (phase == EConcurrentPhase::Expired)
            {
                state.Deadline = execution::MonotonicClock::now();
            }
        }
    } // namespace

    void PrepareStandardConcurrent(EConcurrentPhase phase, SConcurrentState& state)
    {
        if (phase == EConcurrentPhase::Join || phase == EConcurrentPhase::Request)
        {
            state.Standard.emplace(Work);
        }
        PrepareWait(phase, state);
    }

    void PrepareNativeConcurrent(EConcurrentPhase phase, SConcurrentState& state)
    {
        if (phase == EConcurrentPhase::Join || phase == EConcurrentPhase::Request)
        {
            state.Native.emplace(StartNative());
        }
        PrepareWait(phase, state);
    }

    std::uint64_t RunStandardConcurrent(EConcurrentPhase phase, SConcurrentState& state)
    {
        switch (phase)
        {
        case EConcurrentPhase::Start:
            state.Standard.emplace(Work);
            return state.Standard->joinable() ? 1U : 0U;
        case EConcurrentPhase::Join:
        {
            const auto token = state.Standard->get_stop_token();
            state.Standard->join();
            return !state.Standard->joinable() && !token.stop_requested() ? 1U : 0U;
        }
        case EConcurrentPhase::Request:
            return state.Standard->request_stop() &&
                           state.Standard->get_stop_token().stop_requested()
                       ? 1U
                       : 0U;
        case EConcurrentPhase::Lifetime:
        {
            std::jthread worker{Work};
            worker.join();
            return !worker.joinable() ? 1U : 0U;
        }
        case EConcurrentPhase::Ready:
        case EConcurrentPhase::Canceled:
        case EConcurrentPhase::Expired:
        {
            std::unique_lock lock{state.Mutex};
            const auto predicate = [phase]() noexcept { return phase == EConcurrentPhase::Ready; };
            const auto ready =
                state.Deadline
                    ? state.Condition.wait_until(lock, state.Token, *state.Deadline, predicate)
                    : state.Condition.wait(lock, state.Token, predicate);
            const bool expected = phase == EConcurrentPhase::Ready;
            return ready == expected && lock.owns_lock() &&
                           (state.Token.stop_requested() == (phase == EConcurrentPhase::Canceled))
                       ? 1U
                       : 0U;
        }
        }
        return 0;
    }

    std::uint64_t RunNativeConcurrent(EConcurrentPhase phase, SConcurrentState& state)
    {
        switch (phase)
        {
        case EConcurrentPhase::Start:
            state.Native.emplace(StartNative());
            return state.Native->IsJoinable() ? 1U : 0U;
        case EConcurrentPhase::Join:
        {
            const auto token = state.Native->GetToken();
            return state.Native->Join() && !state.Native->IsJoinable() && !token.stop_requested()
                       ? 1U
                       : 0U;
        }
        case EConcurrentPhase::Request:
        {
            const auto requested = state.Native->RequestStop();
            return requested && *requested && state.Native->GetToken().stop_requested() ? 1U : 0U;
        }
        case EConcurrentPhase::Lifetime:
        {
            auto worker = StartNative();
            return worker.Join() && !worker.IsJoinable() ? 1U : 0U;
        }
        case EConcurrentPhase::Ready:
        case EConcurrentPhase::Canceled:
        case EConcurrentPhase::Expired:
        {
            std::unique_lock lock{state.Mutex};
            const auto predicate = [phase]() noexcept { return phase == EConcurrentPhase::Ready; };
            const auto result = execution::WaitForCondition(state.Condition, lock, state.Token,
                                                            state.Deadline, predicate);
            if (!lock.owns_lock())
            {
                return 0;
            }
            if (phase == EConcurrentPhase::Ready)
            {
                return result.has_value() ? 1U : 0U;
            }
            const auto expected = phase == EConcurrentPhase::Canceled
                                      ? std::errc::operation_canceled
                                      : std::errc::timed_out;
            return !result && result.error() == expected ? 1U : 0U;
        }
        }
        return 0;
    }
} // namespace ue::benchmarks
