#include "CancellationTemporalBenchmarkOperations.hpp"

#include <chrono>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    namespace
    {
        using execution::Deadline;
        using execution::MonotonicDuration;

        bool IsWait(ETemporalPhase phase)
        {
            return phase == ETemporalPhase::WaitUntilPending ||
                   phase == ETemporalPhase::WaitUntilReady ||
                   phase == ETemporalPhase::WaitForPending || phase == ETemporalPhase::WaitForReady;
        }

        bool IsReadyWait(ETemporalPhase phase)
        {
            return phase == ETemporalPhase::WaitUntilReady || phase == ETemporalPhase::WaitForReady;
        }

        bool NeedsSource(ETemporalPhase phase)
        {
            return phase == ETemporalPhase::Request || phase == ETemporalPhase::QueryPending ||
                   phase == ETemporalPhase::QueryRequested;
        }

        execution::CancellationSource CreateSource()
        {
            auto result = execution::CancellationSource::Create();
            if (!result)
            {
                throw std::runtime_error("Cancellation source creation failed");
            }
            return std::move(*result);
        }
    } // namespace

    void PrepareStandardTemporal(ETemporalPhase phase, SStandardTemporal& state)
    {
        if (NeedsSource(phase))
        {
            state.Source.emplace();
            state.Token = state.Source->get_token();
            if (phase == ETemporalPhase::QueryRequested && !state.Source->request_stop())
            {
                throw std::runtime_error("Standard request setup failed");
            }
        }
        if (IsWait(phase))
        {
            state.Producer.emplace();
            state.Observer = state.Producer->get_future();
            if (IsReadyWait(phase))
            {
                state.Producer->set_value();
                state.Producer.reset();
            }
        }
        state.Reference = Deadline{MonotonicDuration{123}};
    }

    void PrepareNativeTemporal(ETemporalPhase phase, SNativeTemporal& state)
    {
        if (NeedsSource(phase))
        {
            state.Source = CreateSource();
            state.Token = state.Source.GetToken();
            if (phase == ETemporalPhase::QueryRequested)
            {
                const auto requested = state.Source.RequestStop();
                if (!requested || !*requested)
                {
                    throw std::runtime_error("Native request setup failed");
                }
            }
        }
        if (IsWait(phase))
        {
            auto channel = execution::TCompletionChannel<void>::Create();
            if (!channel)
            {
                throw std::runtime_error("Native channel setup failed");
            }
            state.Channel = std::move(*channel);
            if (IsReadyWait(phase) && !state.Channel.Producer.Publish())
            {
                throw std::runtime_error("Native publication setup failed");
            }
        }
        state.Reference = Deadline{MonotonicDuration{123}};
    }

    std::uint64_t RunStandardTemporal(ETemporalPhase phase, SStandardTemporal& state)
    {
        const MonotonicDuration duration{1};
        switch (phase)
        {
        case ETemporalPhase::Create:
            state.Source.emplace();
            return state.Source->stop_possible() ? 1U : 0U;
        case ETemporalPhase::Request:
            return state.Source->request_stop() && state.Token.stop_requested() ? 1U : 0U;
        case ETemporalPhase::QueryPending:
            return !state.Token.stop_requested() ? 1U : 0U;
        case ETemporalPhase::QueryRequested:
            return state.Token.stop_requested() ? 1U : 0U;
        case ETemporalPhase::DeadlineConstruction:
            return state.Reference + duration == Deadline{MonotonicDuration{124}} ? 1U : 0U;
        case ETemporalPhase::Expiration:
            return state.Reference + duration >= state.Reference ? 1U : 0U;
        case ETemporalPhase::WaitUntilPending:
        case ETemporalPhase::WaitUntilReady:
            return state.Observer.wait_until(Deadline{}) == (IsReadyWait(phase)
                                                                 ? std::future_status::ready
                                                                 : std::future_status::timeout)
                       ? 1U
                       : 0U;
        case ETemporalPhase::WaitForPending:
        case ETemporalPhase::WaitForReady:
            return state.Observer.wait_for(MonotonicDuration::zero()) ==
                           (IsReadyWait(phase) ? std::future_status::ready
                                               : std::future_status::timeout)
                       ? 1U
                       : 0U;
        case ETemporalPhase::Full:
        {
            std::stop_source source;
            const auto token = source.get_token();
            return source.request_stop() && token.stop_requested() ? 1U : 0U;
        }
        }
        return 0;
    }

    std::uint64_t RunNativeTemporal(ETemporalPhase phase, SNativeTemporal& state)
    {
        const MonotonicDuration duration{1};
        switch (phase)
        {
        case ETemporalPhase::Create:
            state.Source = CreateSource();
            return state.Source.IsValid() ? 1U : 0U;
        case ETemporalPhase::Request:
        {
            const auto requested = state.Source.RequestStop();
            return requested && *requested && state.Token.stop_requested() ? 1U : 0U;
        }
        case ETemporalPhase::QueryPending:
            return !state.Token.stop_requested() ? 1U : 0U;
        case ETemporalPhase::QueryRequested:
            return state.Token.stop_requested() ? 1U : 0U;
        case ETemporalPhase::DeadlineConstruction:
        {
            const auto deadline = execution::MakeDeadline(state.Reference, duration);
            return deadline && *deadline == Deadline{MonotonicDuration{124}} ? 1U : 0U;
        }
        case ETemporalPhase::Expiration:
            return execution::IsExpired(state.Reference, state.Reference + duration) ? 1U : 0U;
        case ETemporalPhase::WaitUntilPending:
        case ETemporalPhase::WaitUntilReady:
        {
            const auto result = state.Channel.Observer.WaitUntil(Deadline{});
            return (IsReadyWait(phase) ? result.has_value()
                                       : !result && result.error() == std::errc::timed_out)
                       ? 1U
                       : 0U;
        }
        case ETemporalPhase::WaitForPending:
        case ETemporalPhase::WaitForReady:
        {
            const auto result = state.Channel.Observer.WaitFor(MonotonicDuration::zero());
            return (IsReadyWait(phase) ? result.has_value()
                                       : !result && result.error() == std::errc::timed_out)
                       ? 1U
                       : 0U;
        }
        case ETemporalPhase::Full:
        {
            auto source = CreateSource();
            const auto token = source.GetToken();
            const auto requested = source.RequestStop();
            return requested && *requested && token.stop_requested() ? 1U : 0U;
        }
        }
        return 0;
    }
} // namespace ue::benchmarks
