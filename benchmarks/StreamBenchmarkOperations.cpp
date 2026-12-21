#include "StreamBenchmarkOperations.hpp"

#include <algorithm>
#include <expected>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ue::benchmarks
{
    ReferenceByteStream::ReferenceByteStream(std::size_t capacity) : Bytes_(capacity)
    {
    }

    TResult<std::size_t> ReferenceByteStream::TryWrite(std::span<const std::byte> input)
    {
        if (input.empty())
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
        const std::lock_guard lock{Mutex_};
        if (Closed_)
        {
            return std::unexpected(std::make_error_code(std::errc::broken_pipe));
        }
        if (Count_ == Bytes_.size())
        {
            return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
        }
        const auto count = std::min(input.size(), Bytes_.size() - Count_);
        const auto tail = (Head_ + Count_) % Bytes_.size();
        const auto first = std::min(count, Bytes_.size() - tail);
        std::copy_n(input.data(), first, Bytes_.data() + tail);
        if (count != first)
        {
            std::copy_n(input.data() + first, count - first, Bytes_.data());
        }
        Count_ += count;
        return count;
    }

    TResult<std::size_t> ReferenceByteStream::TryRead(std::span<std::byte> output)
    {
        if (output.empty())
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }
        const std::lock_guard lock{Mutex_};
        if (Count_ == 0)
        {
            if (Closed_)
            {
                return std::size_t{0};
            }
            return std::unexpected(
                std::make_error_code(std::errc::resource_unavailable_try_again));
        }
        const auto count = std::min(output.size(), Count_);
        const auto first = std::min(count, Bytes_.size() - Head_);
        std::copy_n(Bytes_.data() + Head_, first, output.data());
        if (count != first)
        {
            std::copy_n(Bytes_.data(), count - first, output.data() + first);
        }
        Head_ = (Head_ + count) % Bytes_.size();
        Count_ -= count;
        return count;
    }

    TResult<bool> ReferenceByteStream::Close()
    {
        const std::lock_guard lock{Mutex_};
        return !std::exchange(Closed_, true);
    }

    TResult<std::unique_ptr<execution::ByteStream>>
    TryCreateNativeStream(std::size_t capacity) noexcept
    {
        return execution::ByteStream::Create(capacity);
    }

    namespace
    {
        bool IsCount(const TResult<std::size_t>& result, std::size_t count)
        {
            return result && *result == count;
        }

        bool IsError(const TResult<std::size_t>& result, std::errc error)
        {
            return !result && result.error() == error;
        }

        template <typename TStream>
        void Prepare(EStreamPhase phase, TStream& stream, SStreamState& state)
        {
            for (std::size_t i = 0; i < state.Input.size(); ++i)
            {
                state.Input[i] = static_cast<std::byte>(i % 251);
            }
            state.Output.fill(std::byte{255});
            std::size_t initial = 0;
            switch (phase)
            {
            case EStreamPhase::Read:
            case EStreamPhase::PartialRead:
                initial = StreamSmallChunk;
                break;
            case EStreamPhase::PartialWrite:
                initial = StreamCapacity - StreamSmallChunk;
                break;
            case EStreamPhase::Full:
                initial = StreamCapacity;
                break;
            default:
                break;
            }
            if (initial != 0 &&
                !IsCount(stream.TryWrite(std::span{state.Input}.first(initial)), initial))
            {
                throw std::runtime_error("Stream benchmark setup failed");
            }
            if (phase == EStreamPhase::ClosedWrite || phase == EStreamPhase::Eof)
            {
                const auto closed = stream.Close();
                if (!closed || !*closed)
                {
                    throw std::runtime_error("Stream closure setup failed");
                }
            }
        }

        template <typename TStream>
        std::uint64_t Run(EStreamPhase phase, TStream& stream, SStreamState& state)
        {
            const auto input = std::span{state.Input}.first(StreamSmallChunk);
            const auto output = std::span{state.Output}.first(StreamSmallChunk);
            switch (phase)
            {
            case EStreamPhase::Write:
                return IsCount(stream.TryWrite(input), input.size()) ? 1U : 0U;
            case EStreamPhase::PartialWrite:
                return IsCount(stream.TryWrite(state.Input), StreamSmallChunk) ? 1U : 0U;
            case EStreamPhase::Read:
            case EStreamPhase::PartialRead:
            {
                const auto target = phase == EStreamPhase::Read
                                        ? output
                                        : std::span<std::byte>{state.Output};
                const auto read = stream.TryRead(target);
                return IsCount(read, StreamSmallChunk) &&
                               std::equal(input.begin(), input.end(), target.begin()) &&
                               state.Output[StreamSmallChunk] == std::byte{255}
                           ? 1U
                           : 0U;
            }
            case EStreamPhase::Full:
                return IsError(stream.TryWrite(input), std::errc::no_buffer_space) ? 1U : 0U;
            case EStreamPhase::Empty:
                return IsError(stream.TryRead(output), std::errc::resource_unavailable_try_again)
                           ? 1U
                           : 0U;
            case EStreamPhase::ClosedWrite:
                return IsError(stream.TryWrite(input), std::errc::broken_pipe) ? 1U : 0U;
            case EStreamPhase::Eof:
                return IsCount(stream.TryRead(output), 0) ? 1U : 0U;
            case EStreamPhase::Close:
            {
                const auto result = stream.Close();
                return result && *result ? 1U : 0U;
            }
            case EStreamPhase::ReuseSmall:
            case EStreamPhase::ReuseLarge:
            {
                const auto count =
                    phase == EStreamPhase::ReuseSmall ? StreamSmallChunk : StreamLargeChunk;
                const auto source = std::span{state.Input}.first(count);
                const auto target = std::span{state.Output}.first(count);
                return IsCount(stream.TryWrite(source), count) &&
                               IsCount(stream.TryRead(target), count) &&
                               std::equal(source.begin(), source.end(), target.begin())
                           ? 1U
                           : 0U;
            }
            case EStreamPhase::Create:
                break;
            }
            return 0;
        }
    } // namespace

    void PrepareStandardStream(EStreamPhase phase, SStreamState& state)
    {
        if (phase != EStreamPhase::Create)
        {
            state.Standard = std::make_unique<ReferenceByteStream>(StreamCapacity);
            Prepare(phase, *state.Standard, state);
        }
    }

    void PrepareNativeStream(EStreamPhase phase, SStreamState& state)
    {
        if (phase != EStreamPhase::Create)
        {
            auto result = TryCreateNativeStream(StreamCapacity);
            if (!result)
            {
                throw std::runtime_error("Stream creation failed");
            }
            state.Native = std::move(*result);
            Prepare(phase, *state.Native, state);
        }
    }

    std::uint64_t RunStandardStream(EStreamPhase phase, SStreamState& state)
    {
        if (phase == EStreamPhase::Create)
        {
            state.Standard = std::make_unique<ReferenceByteStream>(StreamCapacity);
            return state.Standard ? 1U : 0U;
        }
        return Run(phase, *state.Standard, state);
    }

    std::uint64_t RunNativeStream(EStreamPhase phase, SStreamState& state)
    {
        if (phase == EStreamPhase::Create)
        {
            auto result = TryCreateNativeStream(StreamCapacity);
            if (!result)
            {
                return 0;
            }
            state.Native = std::move(*result);
            return 1;
        }
        return Run(phase, *state.Native, state);
    }

    std::size_t StreamTransferredBytes(EStreamPhase phase) noexcept
    {
        switch (phase)
        {
        case EStreamPhase::Write:
        case EStreamPhase::Read:
        case EStreamPhase::PartialWrite:
        case EStreamPhase::PartialRead:
            return StreamSmallChunk;
        case EStreamPhase::ReuseSmall:
            return 2 * StreamSmallChunk;
        case EStreamPhase::ReuseLarge:
            return 2 * StreamLargeChunk;
        default:
            return 0;
        }
    }
} // namespace ue::benchmarks
