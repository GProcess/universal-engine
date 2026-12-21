#pragma once

#include <ue/execution/Completion.hpp>

#include <cstdint>
#include <future>
#include <optional>

namespace ue::benchmarks
{
    enum class ECompletionPhase
    {
        Create,
        Publish,
        Pending,
        Ready,
        Consume,
        Full
    };

    struct SStandardCompletion
    {
        std::optional<std::promise<int>> Producer;
        std::future<int> Observer;
    };

    using TNativeCompletion = execution::TCompletionChannel<int>;

    [[nodiscard]] SStandardCompletion MakeStandardCompletion();
    [[nodiscard]] TNativeCompletion MakeNativeCompletion();

    [[nodiscard]] std::uint64_t RunStandardCompletion(ECompletionPhase phase,
                                                      SStandardCompletion& channel);
    [[nodiscard]] std::uint64_t RunNativeCompletion(ECompletionPhase phase,
                                                    TNativeCompletion& channel);
} // namespace ue::benchmarks
