#pragma once

#include <ue/execution/ByteStream.hpp>
#include <ue/execution/ConditionWait.hpp>
#include <ue/execution/EventSource.hpp>
#include <ue/execution/MessageChannel.hpp>

#include <condition_variable>
#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <new>
#include <span>
#include <stop_token>
#include <system_error>
#include <utility>

namespace ue::execution
{
    namespace detail
    {
        // Readiness and mutation use the same native mutex. Only internal,
        // nonthrowing predicates and operations are supplied here.
        template <typename TReady, typename TApply>
        [[nodiscard]] auto WaitAndApply(std::mutex& mutex, std::condition_variable_any& condition,
                                        std::stop_token token, const OptionalDeadline& deadline,
                                        TReady ready, TApply apply) noexcept -> decltype(apply())
        {
            try
            {
                std::unique_lock lock{mutex};
                const auto waited =
                    WaitForCondition(condition, lock, std::move(token), deadline, ready);
                if (!waited)
                {
                    return std::unexpected(waited.error());
                }
                auto result = apply();
                if (result)
                {
                    condition.notify_all();
                }
                return result;
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        template <typename TResultType>
        [[nodiscard]] TResultType NotifyOnSuccess(std::condition_variable_any& condition,
                                                  TResultType result) noexcept
        {
            if (result)
            {
                condition.notify_all();
            }
            return result;
        }
    } // namespace detail

    // Optional observation vocabulary, not a mandatory invocation result.
    // The outcome and effects are independently observed facts.
    enum class EObservedOutcome
    {
        Success,
        Failure,
        Partial,
        Cancelled,
        Expired,
        Indeterminate
    };

    enum class EObservedEffects
    {
        None,
        Applied,
        Partial,
        Indeterminate
    };

    struct SInteractionObservation
    {
        EObservedOutcome Outcome = EObservedOutcome::Indeterminate;
        EObservedEffects Effects = EObservedEffects::Indeterminate;
        std::error_code Diagnostic{};
    };

    enum class ETransferStop
    {
        Completed,
        EndOfStream,
        Failed,
        Cancelled,
        Expired
    };

    // Exact local progress, including on interruption.
    struct STransferProgress
    {
        std::size_t Transferred = 0;
        ETransferStop Stop = ETransferStop::Completed;
        std::error_code Error{};
    };

    namespace detail
    {
        [[nodiscard]] inline STransferProgress TransferFailure(std::size_t count,
                                                               std::error_code error) noexcept
        {
            if (error == std::errc::operation_canceled)
            {
                return {count, ETransferStop::Cancelled, error};
            }
            if (error == std::errc::timed_out)
            {
                return {count, ETransferStop::Expired, error};
            }
            return {count, ETransferStop::Failed, error};
        }
    } // namespace detail

    // Owns the direct mechanism privately. End all operations and waits
    // before destruction. No implicit stop, join or worker.
    template <CMessagePayload T> class TWaitingMessageChannel final
    {
        using Channel = TMessageChannel<T>;

    public:
        using Pointer = typename Channel::Pointer;

        TWaitingMessageChannel(const TWaitingMessageChannel&) = delete;
        TWaitingMessageChannel& operator=(const TWaitingMessageChannel&) = delete;
        TWaitingMessageChannel(TWaitingMessageChannel&&) = delete;
        TWaitingMessageChannel& operator=(TWaitingMessageChannel&&) = delete;
        ~TWaitingMessageChannel() = default;

        [[nodiscard]] static TResult<std::unique_ptr<TWaitingMessageChannel>>
        Create(std::size_t capacity) noexcept
        {
            auto owner = Channel::Create(capacity);
            if (!owner)
            {
                return std::unexpected(owner.error());
            }
            try
            {
                return std::unique_ptr<TWaitingMessageChannel>{
                    new TWaitingMessageChannel(std::move(*owner))};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] std::size_t Capacity() const noexcept
        {
            return Channel_->Capacity();
        }

        [[nodiscard]] TResult<void> TrySend(Pointer& message) noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Channel_->TrySend(message));
        }

        [[nodiscard]] TResult<Pointer> TryReceive() noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Channel_->TryReceive());
        }

        [[nodiscard]] TResult<void> Send(Pointer& message, std::stop_token token,
                                         const OptionalDeadline& deadline) noexcept
        {
            if (!message)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            return detail::WaitAndApply(
                Channel_->Mutex_, Condition_, std::move(token), deadline,
                [&]() noexcept { return Channel_->Closed_ || Channel_->Count_ < Capacity(); },
                [&]() noexcept { return Channel_->SendLocked(message); });
        }

        [[nodiscard]] TResult<Pointer> Receive(std::stop_token token,
                                               const OptionalDeadline& deadline) noexcept
        {
            return detail::WaitAndApply(
                Channel_->Mutex_, Condition_, std::move(token), deadline,
                [&]() noexcept { return Channel_->Closed_ || Channel_->Count_ != 0; },
                [&]() noexcept { return Channel_->ReceiveLocked(); });
        }

        [[nodiscard]] TResult<bool> Close() noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Channel_->Close());
        }

    private:
        explicit TWaitingMessageChannel(std::unique_ptr<Channel> owner) : Channel_(std::move(owner))
        {
        }

        std::unique_ptr<Channel> Channel_;
        std::condition_variable_any Condition_;
    };

    // Owns the direct mechanism privately. End all operations and waits
    // before destruction. No implicit stop, join or worker.
    template <CEventPayload T> class TWaitingEventSource final
    {
        using Source = TEventSource<T>;

    public:
        using Event = typename Source::Event;
        using Subscription = typename Source::Subscription;

        TWaitingEventSource(const TWaitingEventSource&) = delete;
        TWaitingEventSource& operator=(const TWaitingEventSource&) = delete;
        TWaitingEventSource(TWaitingEventSource&&) = delete;
        TWaitingEventSource& operator=(TWaitingEventSource&&) = delete;
        ~TWaitingEventSource() = default;

        [[nodiscard]] static TResult<std::unique_ptr<TWaitingEventSource>>
        Create(std::size_t maxSubscriptions, std::size_t capacity) noexcept
        {
            auto owner = Source::Create(maxSubscriptions, capacity);
            if (!owner)
            {
                return std::unexpected(owner.error());
            }
            try
            {
                return std::unique_ptr<TWaitingEventSource>{
                    new TWaitingEventSource(std::move(*owner))};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        // Subscription admission remains an explicit immediate operation.
        [[nodiscard]] TResult<Subscription> Subscribe() noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Source_->Subscribe());
        }

        [[nodiscard]] TResult<std::size_t> Unsubscribe(const Subscription& subscription) noexcept
        {
            std::unique_ptr<typename Source::SQueue> retired;
            try
            {
                const std::lock_guard lock{Source_->Mutex_};
                if (!Source_->DetachLocked(subscription, retired))
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }
                Condition_.notify_all();
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
            // Invalidate and notify before arbitrary last-owner deleters run.
            return retired->Count;
        }

        [[nodiscard]] TResult<std::size_t> TryPublish(const Event& event) noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Source_->TryPublish(event));
        }

        [[nodiscard]] TResult<Event> TryReceive(const Subscription& subscription) noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Source_->TryReceive(subscription));
        }

        [[nodiscard]] TResult<std::size_t> Publish(const Event& event, std::stop_token token,
                                                   const OptionalDeadline& deadline) noexcept
        {
            if (!event || event.use_count() == 0)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            return detail::WaitAndApply(
                Source_->Mutex_, Condition_, std::move(token), deadline,
                [&]() noexcept
                {
                    if (Source_->Closed_)
                    {
                        return true;
                    }
                    for (const auto& queue : Source_->Slots_)
                    {
                        if (queue && queue->Count == Source_->Capacity_)
                        {
                            return false;
                        }
                    }
                    return true;
                },
                [&]() noexcept { return Source_->PublishLocked(event); });
        }

        [[nodiscard]] TResult<Event> Receive(const Subscription& subscription,
                                             std::stop_token token,
                                             const OptionalDeadline& deadline) noexcept
        {
            return detail::WaitAndApply(
                Source_->Mutex_, Condition_, std::move(token), deadline,
                [&]() noexcept
                {
                    const auto* queue = Source_->Find(subscription);
                    return queue == nullptr || Source_->Closed_ || queue->Count != 0;
                },
                [&]() noexcept { return Source_->ReceiveLocked(subscription); });
        }

        [[nodiscard]] TResult<bool> Close() noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Source_->Close());
        }

    private:
        explicit TWaitingEventSource(std::unique_ptr<Source> owner) : Source_(std::move(owner))
        {
        }

        std::unique_ptr<Source> Source_;
        std::condition_variable_any Condition_;
    };

    // Owns the direct mechanism privately. End all operations and waits
    // before destruction. No implicit stop, join or worker.
    class WaitingByteStream final
    {
        using Stream = ByteStream;

    public:
        WaitingByteStream(const WaitingByteStream&) = delete;
        WaitingByteStream& operator=(const WaitingByteStream&) = delete;
        WaitingByteStream(WaitingByteStream&&) = delete;
        WaitingByteStream& operator=(WaitingByteStream&&) = delete;
        ~WaitingByteStream() = default;

        [[nodiscard]] static TResult<std::unique_ptr<WaitingByteStream>>
        Create(std::size_t capacity) noexcept
        {
            auto owner = Stream::Create(capacity);
            if (!owner)
            {
                return std::unexpected(owner.error());
            }
            try
            {
                return std::unique_ptr<WaitingByteStream>{new WaitingByteStream(std::move(*owner))};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        [[nodiscard]] std::size_t Capacity() const noexcept
        {
            return Stream_->Capacity();
        }

        [[nodiscard]] TResult<std::size_t> TryWrite(std::span<const std::byte> input) noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Stream_->TryWrite(input));
        }

        [[nodiscard]] TResult<std::size_t> TryRead(std::span<std::byte> output) noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Stream_->TryRead(output));
        }

        [[nodiscard]] TResult<std::size_t> Write(std::span<const std::byte> input,
                                                 std::stop_token token,
                                                 const OptionalDeadline& deadline) noexcept
        {
            if (input.empty())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            return detail::WaitAndApply(
                Stream_->Mutex_, Condition_, std::move(token), deadline,
                [&]() noexcept { return Stream_->Closed_ || Stream_->Count_ < Capacity(); },
                [&]() noexcept { return Stream_->WriteLocked(input); });
        }

        [[nodiscard]] TResult<std::size_t> Read(std::span<std::byte> output, std::stop_token token,
                                                const OptionalDeadline& deadline) noexcept
        {
            if (output.empty())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            return detail::WaitAndApply(
                Stream_->Mutex_, Condition_, std::move(token), deadline,
                [&]() noexcept { return Stream_->Closed_ || Stream_->Count_ != 0; },
                [&]() noexcept { return Stream_->ReadLocked(output); });
        }

        // Aggregate transfers are not atomic across individual prefixes.
        // Empty aggregate requests complete without waiting or effects.
        [[nodiscard]] STransferProgress WriteAll(std::span<const std::byte> input,
                                                 std::stop_token token,
                                                 const OptionalDeadline& deadline) noexcept
        {
            std::size_t count = 0;
            while (count < input.size())
            {
                const auto result = Write(input.subspan(count), token, deadline);
                if (!result)
                {
                    return detail::TransferFailure(count, result.error());
                }
                count += *result;
            }
            return {count, ETransferStop::Completed, {}};
        }

        [[nodiscard]] STransferProgress ReadAll(std::span<std::byte> output, std::stop_token token,
                                                const OptionalDeadline& deadline) noexcept
        {
            std::size_t count = 0;
            while (count < output.size())
            {
                const auto result = Read(output.subspan(count), token, deadline);
                if (!result)
                {
                    return detail::TransferFailure(count, result.error());
                }
                if (*result == 0)
                {
                    return {count, ETransferStop::EndOfStream, {}};
                }
                count += *result;
            }
            return {count, ETransferStop::Completed, {}};
        }

        [[nodiscard]] TResult<bool> Close() noexcept
        {
            return detail::NotifyOnSuccess(Condition_, Stream_->Close());
        }

    private:
        explicit WaitingByteStream(std::unique_ptr<Stream> owner) : Stream_(std::move(owner))
        {
        }

        std::unique_ptr<Stream> Stream_;
        std::condition_variable_any Condition_;
    };
} // namespace ue::execution
