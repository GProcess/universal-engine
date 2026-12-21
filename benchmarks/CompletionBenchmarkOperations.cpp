#include "CompletionBenchmarkOperations.hpp"

#include <chrono>
#include <stdexcept>
#include <utility>

namespace ue::benchmarks
{
    SStandardCompletion MakeStandardCompletion()
    {
        std::promise<int> producer;
        auto observer = producer.get_future();
        return {std::move(producer), std::move(observer)};
    }

    TNativeCompletion MakeNativeCompletion()
    {
        auto channel = TNativeCompletion::Create();
        if (!channel)
        {
            throw std::runtime_error("Completion creation failed");
        }
        return std::move(*channel);
    }

    std::uint64_t RunStandardCompletion(ECompletionPhase phase, SStandardCompletion& channel)
    {
        switch (phase)
        {
        case ECompletionPhase::Create:
            channel = MakeStandardCompletion();
            return channel.Producer && channel.Observer.valid() ? 1U : 0U;
        case ECompletionPhase::Publish:
            channel.Producer->set_value(42);
            channel.Producer.reset();
            return 1U;
        case ECompletionPhase::Pending:
            return channel.Observer.wait_for(std::chrono::seconds::zero()) ==
                           std::future_status::timeout
                       ? 1U
                       : 0U;
        case ECompletionPhase::Ready:
            return channel.Observer.wait_for(std::chrono::seconds::zero()) ==
                           std::future_status::ready
                       ? 1U
                       : 0U;
        case ECompletionPhase::Consume:
            return static_cast<std::uint64_t>(channel.Observer.get());
        case ECompletionPhase::Full:
            channel = MakeStandardCompletion();
            channel.Producer->set_value(42);
            channel.Producer.reset();
            return static_cast<std::uint64_t>(channel.Observer.get());
        }
        return 0;
    }

    std::uint64_t RunNativeCompletion(ECompletionPhase phase, TNativeCompletion& channel)
    {
        switch (phase)
        {
        case ECompletionPhase::Create:
            channel = MakeNativeCompletion();
            return channel.Producer.IsValid() && channel.Observer.IsValid() ? 1U : 0U;
        case ECompletionPhase::Publish:
            return channel.Producer.Publish(42).has_value() ? 1U : 0U;
        case ECompletionPhase::Pending:
        case ECompletionPhase::Ready:
        {
            const auto ready = channel.Observer.IsReady();
            return ready && *ready == (phase == ECompletionPhase::Ready) ? 1U : 0U;
        }
        case ECompletionPhase::Consume:
        {
            const auto value = channel.Observer.Consume();
            return value ? static_cast<std::uint64_t>(*value) : 0U;
        }
        case ECompletionPhase::Full:
        {
            channel = MakeNativeCompletion();
            if (!channel.Producer.Publish(42))
            {
                return 0;
            }
            const auto value = channel.Observer.Consume();
            return value ? static_cast<std::uint64_t>(*value) : 0U;
        }
        }
        return 0;
    }
} // namespace ue::benchmarks
