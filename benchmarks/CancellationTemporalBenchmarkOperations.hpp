#pragma once

#include <ue/execution/Cancellation.hpp>
#include <ue/execution/Completion.hpp>
#include <ue/execution/Temporal.hpp>

#include <cstdint>
#include <future>
#include <optional>
#include <stop_token>

namespace ue::benchmarks
{
    enum class ETemporalPhase
    {
        Create,
        Request,
        QueryPending,
        QueryRequested,
        DeadlineConstruction,
        Expiration,
        WaitUntilPending,
        WaitUntilReady,
        WaitForPending,
        WaitForReady,
        Full
    };

    struct SStandardTemporal
    {
        std::optional<std::stop_source> Source;
        std::stop_token Token;
        std::optional<std::promise<void>> Producer;
        std::future<void> Observer;
        execution::Deadline Reference{};
    };

    struct SNativeTemporal
    {
        execution::CancellationSource Source;
        std::stop_token Token;
        execution::TCompletionChannel<void> Channel;
        execution::Deadline Reference{};
    };

    void PrepareStandardTemporal(ETemporalPhase phase, SStandardTemporal& state);
    void PrepareNativeTemporal(ETemporalPhase phase, SNativeTemporal& state);
    [[nodiscard]] std::uint64_t RunStandardTemporal(ETemporalPhase phase, SStandardTemporal& state);
    [[nodiscard]] std::uint64_t RunNativeTemporal(ETemporalPhase phase, SNativeTemporal& state);
} // namespace ue::benchmarks
