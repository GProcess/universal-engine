#include "MessageBenchmarkOperations.hpp"

#include <expected>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    ReferenceMessageChannel::ReferenceMessageChannel(std::size_t capacity) : Slots_(capacity)
    {
    }

    std::size_t ReferenceMessageChannel::Capacity() const noexcept
    {
        return Slots_.size();
    }

    TResult<void> ReferenceMessageChannel::TrySend(std::unique_ptr<int>& message)
    {
        if (!message)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
        const std::lock_guard lock{Mutex_};
        if (Closed_)
        {
            return std::unexpected(std::make_error_code(std::errc::broken_pipe));
        }
        if (Size_ == Slots_.size())
        {
            return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
        }
        Slots_[(Head_ + Size_) % Slots_.size()].swap(message);
        ++Size_;
        return {};
    }

    TResult<std::unique_ptr<int>> ReferenceMessageChannel::TryReceive()
    {
        const std::lock_guard lock{Mutex_};
        if (Size_ == 0)
        {
            return std::unexpected(std::make_error_code(
                Closed_ ? std::errc::broken_pipe : std::errc::resource_unavailable_try_again));
        }
        auto received = std::move(Slots_[Head_]);
        Head_ = (Head_ + 1) % Slots_.size();
        --Size_;
        return received;
    }

    TResult<bool> ReferenceMessageChannel::Close()
    {
        const std::lock_guard lock{Mutex_};
        return !std::exchange(Closed_, true);
    }

    TResult<std::unique_ptr<NativeMessageChannel>>
    TryCreateNativeMessage(std::size_t capacity) noexcept
    {
        return NativeMessageChannel::Create(capacity);
    }

    namespace
    {
        constexpr std::size_t Capacity = 8;
        constexpr int Payload = 73;

        std::unique_ptr<NativeMessageChannel> CreateNative()
        {
            auto result = TryCreateNativeMessage(Capacity);
            if (!result)
            {
                throw std::runtime_error("Native channel creation failed");
            }
            return std::move(*result);
        }

        template <typename TChannel>
        void Prepare(EMessagePhase phase, TChannel& channel, SMessageState& state)
        {
            if (phase == EMessagePhase::Send || phase == EMessagePhase::Full ||
                phase == EMessagePhase::Closed || phase == EMessagePhase::Reuse ||
                phase == EMessagePhase::Receive)
            {
                state.Message = std::make_unique<int>(Payload);
                state.Identity = state.Message.get();
            }
            if (phase == EMessagePhase::Receive && !channel.TrySend(state.Message))
            {
                throw std::runtime_error("Receive setup failed");
            }
            if (phase == EMessagePhase::Full)
            {
                for (std::size_t i = 0; i < Capacity; ++i)
                {
                    auto message = std::make_unique<int>(Payload);
                    if (!channel.TrySend(message))
                    {
                        throw std::runtime_error("Full setup failed");
                    }
                }
            }
            if (phase == EMessagePhase::Closed && !channel.Close())
            {
                throw std::runtime_error("Close setup failed");
            }
        }

        template <typename TChannel>
        std::uint64_t Run(EMessagePhase phase, TChannel& channel, SMessageState& state)
        {
            switch (phase)
            {
            case EMessagePhase::Send:
                return channel.TrySend(state.Message) && !state.Message ? 1U : 0U;
            case EMessagePhase::Receive:
            {
                auto result = channel.TryReceive();
                if (!result)
                {
                    return 0;
                }
                state.Message = std::move(*result);
                return state.Message.get() == state.Identity && *state.Message == Payload ? 1U : 0U;
            }
            case EMessagePhase::Full:
            case EMessagePhase::Closed:
            {
                const auto result = channel.TrySend(state.Message);
                const auto expected = phase == EMessagePhase::Full ? std::errc::no_buffer_space
                                                                   : std::errc::broken_pipe;
                return !result && result.error() == expected &&
                               state.Message.get() == state.Identity
                           ? 1U
                           : 0U;
            }
            case EMessagePhase::Empty:
            {
                const auto result = channel.TryReceive();
                return !result && result.error() == std::errc::resource_unavailable_try_again ? 1U
                                                                                              : 0U;
            }
            case EMessagePhase::Reuse:
            {
                if (!channel.TrySend(state.Message) || state.Message)
                {
                    return 0;
                }
                auto result = channel.TryReceive();
                if (!result)
                {
                    return 0;
                }
                state.Message = std::move(*result);
                return state.Message.get() == state.Identity && *state.Message == Payload ? 1U : 0U;
            }
            case EMessagePhase::Close:
            {
                const auto result = channel.Close();
                return result && *result ? 1U : 0U;
            }
            case EMessagePhase::Create:
                break;
            }
            return 0;
        }
    } // namespace

    void PrepareStandardMessage(EMessagePhase phase, SMessageState& state)
    {
        if (phase != EMessagePhase::Create)
        {
            state.Standard = std::make_unique<ReferenceMessageChannel>(Capacity);
            Prepare(phase, *state.Standard, state);
        }
    }

    void PrepareNativeMessage(EMessagePhase phase, SMessageState& state)
    {
        if (phase != EMessagePhase::Create)
        {
            state.Native = CreateNative();
            Prepare(phase, *state.Native, state);
        }
    }

    std::uint64_t RunStandardMessage(EMessagePhase phase, SMessageState& state)
    {
        if (phase == EMessagePhase::Create)
        {
            state.Standard = std::make_unique<ReferenceMessageChannel>(Capacity);
            return state.Standard->Capacity() == Capacity ? 1U : 0U;
        }
        return Run(phase, *state.Standard, state);
    }

    std::uint64_t RunNativeMessage(EMessagePhase phase, SMessageState& state)
    {
        if (phase == EMessagePhase::Create)
        {
            state.Native = CreateNative();
            return state.Native->Capacity() == Capacity ? 1U : 0U;
        }
        return Run(phase, *state.Native, state);
    }
} // namespace ue::benchmarks
