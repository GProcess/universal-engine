#include "ExecutionInteraction.hpp"

#include <ue/execution/Cancellation.hpp>
#include <ue/execution/Completion.hpp>
#include <ue/execution/ExecutionContextView.hpp>
#include <ue/execution/ExecutionLifecycle.hpp>
#include <ue/execution/ExecutionWorker.hpp>
#include <ue/execution/FlowControl.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <future>
#include <latch>
#include <memory>
#include <span>
#include <stop_token>
#include <system_error>
#include <utility>

namespace
{
    using namespace ue::execution;
    using Byte = std::byte;
    constexpr std::size_t Total = 257;
    constexpr auto Watchdog = std::chrono::seconds{10};

    Byte Pattern(std::size_t index, unsigned int seed) noexcept
    {
        return static_cast<Byte>((index + seed) % 251);
    }

    bool Pipeline()
    {
        // Explicit synchronous context selection; asynchronous work receives
        // only an owned value, never a borrowed authority or metadata view.
        const unsigned int seed = 7;
        const ue::authority::AuthorityGrant held;
        const ue::authority::AuthorityGrant foreign;
        const std::array scope{std::cref(held)};
        const std::array refusedScope{std::cref(foreign)};
        const ExecutionContextView parent{ue::information::ValueView::Borrow(seed), scope};
        const auto restricted = parent.Restrict({}, parent.Information());
        const auto refused = parent.Restrict(refusedScope);
        if (!restricted || !restricted->Authority().empty() || refused ||
            refused.error() != std::errc::permission_denied)
        {
            return false;
        }
        const auto* selected = restricted->Information().TryGet<unsigned int>();
        if (selected == nullptr || *selected != seed)
        {
            return false;
        }

        auto messages = TWaitingMessageChannel<unsigned int>::Create(1);
        auto events = TWaitingEventSource<std::size_t>::Create(1, 1);
        auto stream = WaitingByteStream::Create(3);
        auto completion = TCompletionChannel<std::size_t>::Create();
        if (!messages || !events || !stream || !completion)
        {
            return false;
        }
        const auto subscription = (*events)->Subscribe();
        auto command = std::make_unique<unsigned int>(*selected);
        const auto event = std::make_shared<const std::size_t>(Total);
        const auto deadline = MonotonicClock::now() + Watchdog;
        const auto sent = (*messages)->TrySend(command);
        if (!subscription || !sent || command)
        {
            return false;
        }

        ExecutionLifecycle lifecycle;
        if (!lifecycle.Accept() || !lifecycle.MarkPending() || !lifecycle.Start())
        {
            return false;
        }
        auto worker = ExecutionWorker::Start(
            [&, producer = std::move(completion->Producer)](std::stop_token token) mutable noexcept
            {
                std::size_t produced = 0;
                const auto received = (*messages)->Receive(token, deadline);
                if (received)
                {
                    for (; produced < Total; ++produced)
                    {
                        const std::array input{Pattern(produced, **received)};
                        const auto write = (*stream)->Write(input, token, deadline);
                        if (!write || *write != input.size())
                        {
                            break;
                        }
                    }
                }
                const auto closed = (*stream)->Close();
                if (produced == Total && closed && *closed)
                {
                    const auto published = (*events)->Publish(event, token, deadline);
                    if (published && *published == 1)
                    {
                        static_cast<void>(producer.Publish(std::move(produced)));
                    }
                }
                // Closure wakes readers even if the operation failed.
                static_cast<void>((*events)->Close());
            });
        if (!worker)
        {
            return false;
        }

        std::size_t consumed = 0;
        std::array<Byte, 2> output{};
        while (consumed < Total)
        {
            const auto read = (*stream)->Read(output, {}, deadline);
            if (!read || *read == 0 || *read > Total - consumed)
            {
                return false;
            }
            for (std::size_t i = 0; i < *read; ++i)
            {
                if (output[i] != Pattern(consumed + i, seed))
                {
                    return false;
                }
            }
            consumed += *read;
        }
        const auto eof = (*stream)->Read(output, {}, deadline);
        const auto observed = (*events)->Receive(*subscription, {}, deadline);
        const auto ready = completion->Observer.WaitUntil(deadline);
        if (!eof || *eof != 0 || !observed || observed->get() != event.get() || !ready)
        {
            return false;
        }
        const auto result = completion->Observer.Consume();
        const auto joined = worker->Join();
        const auto terminated = lifecycle.Terminate();
        return result && *result == Total && consumed == Total && joined && terminated &&
               lifecycle.IsTerminal() && !completion->Observer.IsValid();
    }

    struct SInterrupted
    {
        STransferProgress Progress;
        bool Acknowledged;
    };

    bool Interruption()
    {
        auto stream = WaitingByteStream::Create(2);
        auto cancellation = CancellationSource::Create();
        auto completion = TCompletionChannel<SInterrupted>::Create();
        if (!stream || !cancellation || !completion)
        {
            return false;
        }
        ExecutionLifecycle lifecycle;
        if (!lifecycle.Accept() || !lifecycle.Start())
        {
            return false;
        }

        const std::array input{Byte{1}, Byte{2}, Byte{3}, Byte{4}};
        const auto deadline = MonotonicClock::now() + Watchdog;
        const auto token = cancellation->GetToken();
        std::latch staged{1};
        std::latch release{1};
        bool stagedSuccess = false;
        auto worker = ExecutionWorker::Start(
            [&, producer = std::move(completion->Producer)](std::stop_token) mutable noexcept
            {
                const auto first = (*stream)->TryWrite(std::span{input}.first(2));
                stagedSuccess = first && *first == 2;
                staged.count_down();
                SInterrupted outcome{{0, ETransferStop::Failed,
                                      std::make_error_code(std::errc::io_error)}, false};
                if (stagedSuccess)
                {
                    outcome.Progress = (*stream)->WriteAll(std::span{input}.subspan(2), token,
                                                           deadline);
                    outcome.Progress.Transferred += 2;
                    CancellationAcknowledgement acknowledgement{token};
                    if (outcome.Progress.Stop == ETransferStop::Cancelled)
                    {
                        const auto acknowledged = acknowledgement.Acknowledge();
                        outcome.Acknowledged = acknowledged && *acknowledged;
                    }
                }
                static_cast<void>((*stream)->Close());
                static_cast<void>(producer.Publish(std::move(outcome)));
                // Completion does not imply actual native termination.
                release.wait();
            });
        if (!worker)
        {
            return false;
        }
        staged.wait();
        const auto expired = completion->Observer.WaitUntil(Deadline::min());
        const auto requested = cancellation->RequestStop();
        const auto ready = completion->Observer.WaitUntil(deadline);
        bool valid = stagedSuccess && !expired && expired.error() == std::errc::timed_out &&
                     requested && *requested && ready &&
                     lifecycle.State() == EExecutionState::Running;
        if (ready)
        {
            const auto result = completion->Observer.Consume();
            valid = valid && result && result->Acknowledged && result->Progress.Transferred == 2 &&
                    result->Progress.Stop == ETransferStop::Cancelled &&
                    result->Progress.Error == std::errc::operation_canceled;
        }
        // Always release the worker before any return, including failed checks.
        release.count_down();
        const auto joined = worker->Join();
        const auto terminated = lifecycle.Terminate();
        std::array output{Byte{99}, Byte{99}, Byte{99}};
        const auto read = (*stream)->ReadAll(output, {}, deadline);
        return valid && joined && terminated && lifecycle.IsTerminal() &&
               read.Transferred == 2 && read.Stop == ETransferStop::EndOfStream &&
               !read.Error && output == std::array{Byte{1}, Byte{2}, Byte{99}};
    }

    bool Abandonment()
    {
        auto completion = TCompletionChannel<unsigned int>::Create();
        if (!completion)
        {
            return false;
        }
        auto worker = ExecutionWorker::Start(
            [producer = std::move(completion->Producer)](std::stop_token) mutable noexcept
            {
                // Relinquish the producer without publishing a business result.
                producer = TCompletionProducer<unsigned int>{};
            });
        if (!worker || !worker->Join())
        {
            return false;
        }
        const auto ready = completion->Observer.IsReady();
        const auto result = completion->Observer.Consume();
        const SInteractionObservation unknown{};
        return ready && *ready && !result &&
               result.error() == std::future_errc::broken_promise &&
               unknown.Outcome == EObservedOutcome::Indeterminate &&
               unknown.Effects == EObservedEffects::Indeterminate;
    }
} // namespace

namespace sdk_example
{
    bool RunExecutionInteraction()
    {
        return Pipeline() && Interruption() && Abandonment();
    }
} // namespace sdk_example
