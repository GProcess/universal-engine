#include <ue/execution/ByteStream.hpp>
#include <ue/execution/ExecutionWorker.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <latch>
#include <limits>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace
{
    using ue::execution::ByteStream;
    using ue::execution::ExecutionWorker;
    using Byte = std::byte;

    static_assert(!std::is_copy_constructible_v<ByteStream>);
    static_assert(!std::is_move_constructible_v<ByteStream>);
    static_assert(!std::is_copy_assignable_v<ByteStream>);
    static_assert(!std::is_move_assignable_v<ByteStream>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }
        return condition;
    }

    template <typename T> bool IsError(const ue::TResult<T>& result, std::errc error)
    {
        return !result && result.error() == error;
    }

    bool IsCount(const ue::TResult<std::size_t>& result, std::size_t count)
    {
        return result && *result == count;
    }

    bool TestBoundsAndClosure()
    {
        if (!Check(IsError(ByteStream::Create(0), std::errc::invalid_argument) &&
                       IsError(ByteStream::Create(std::numeric_limits<std::size_t>::max()),
                               std::errc::value_too_large),
                   "Reject invalid capacities"))
        {
            return false;
        }
        auto stream = ByteStream::Create(1);
        if (!stream)
        {
            return false;
        }
        const std::array input{Byte{1}, Byte{2}};
        std::array output{Byte{99}, Byte{99}};
        if (!Check((*stream)->Capacity() == 1 &&
                       IsError((*stream)->TryWrite({}), std::errc::invalid_argument) &&
                       IsError((*stream)->TryRead({}), std::errc::invalid_argument) &&
                       IsError((*stream)->TryRead(output),
                               std::errc::resource_unavailable_try_again) &&
                       output == std::array{Byte{99}, Byte{99}},
                   "Empty and invalid transfers leave destination unchanged"))
        {
            return false;
        }
        if (!Check(IsCount((*stream)->TryWrite(input), 1) &&
                       IsError((*stream)->TryWrite(input), std::errc::no_buffer_space) &&
                       IsCount((*stream)->TryRead(output), 1) &&
                       output == std::array{Byte{1}, Byte{99}} &&
                       IsCount((*stream)->TryWrite(std::span{input}.subspan(1)), 1),
                   "Partial transfers and capacity-one reuse"))
        {
            return false;
        }
        const auto closed = (*stream)->Close();
        const auto again = (*stream)->Close();
        output.fill(Byte{99});
        if (!Check(closed && *closed && again && !*again &&
                       IsError((*stream)->TryWrite(input), std::errc::broken_pipe) &&
                       IsError((*stream)->TryWrite({}), std::errc::invalid_argument) &&
                       IsError((*stream)->TryRead({}), std::errc::invalid_argument) &&
                       IsCount((*stream)->TryRead(output), 1) &&
                       output == std::array{Byte{2}, Byte{99}},
                   "Close rejects writes but preserves admitted bytes"))
        {
            return false;
        }
        output.fill(Byte{99});
        return Check(IsCount((*stream)->TryRead(output), 0) &&
                         IsCount((*stream)->TryRead(output), 0) &&
                         output == std::array{Byte{99}, Byte{99}},
                     "Permanent EOF leaves destination unchanged");
    }

    bool TestProgressiveModel()
    {
        // Independent queue oracle. Transfer far more than capacity, including
        // both wraparound directions and nonuniform partial transfer lengths.
        for (std::size_t capacity = 1; capacity <= 17; ++capacity)
        {
            auto stream = ByteStream::Create(capacity);
            if (!stream)
            {
                return false;
            }
            std::deque<Byte> expected;
            std::array<Byte, 23> input{};
            std::array<Byte, 23> output{};
            for (std::size_t step = 0; step < 257; ++step)
            {
                const auto writeSize = 1 + (step * 7) % input.size();
                const auto readSize = 1 + (step * 11) % output.size();
                for (std::size_t i = 0; i < writeSize; ++i)
                {
                    input[i] = static_cast<Byte>((step + i) % 256);
                }
                const auto count = std::min(writeSize, capacity - expected.size());
                const auto written = (*stream)->TryWrite(std::span{input}.first(writeSize));
                if (count == 0)
                {
                    if (!IsError(written, std::errc::no_buffer_space))
                    {
                        return false;
                    }
                }
                else if (!IsCount(written, count))
                {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i)
                {
                    expected.push_back(input[i]);
                }
                input.fill(Byte{0});
                output.fill(Byte{99});
                const auto available = std::min(readSize, expected.size());
                const auto read = (*stream)->TryRead(std::span{output}.first(readSize));
                if (available == 0)
                {
                    if (!IsError(read, std::errc::resource_unavailable_try_again))
                    {
                        return false;
                    }
                }
                else if (!IsCount(read, available))
                {
                    return false;
                }
                for (std::size_t i = 0; i < available; ++i)
                {
                    if (output[i] != expected.front())
                    {
                        return false;
                    }
                    expected.pop_front();
                }
                for (std::size_t i = available; i < output.size(); ++i)
                {
                    if (output[i] != Byte{99})
                    {
                        return false;
                    }
                }
            }
            const auto closed = (*stream)->Close();
            if (!closed || !*closed ||
                !IsCount((*stream)->TryRead(output), expected.size()))
            {
                return false;
            }
            for (std::size_t i = 0; i < expected.size(); ++i)
            {
                if (output[i] != expected[i])
                {
                    return false;
                }
            }
            if (!IsCount((*stream)->TryRead(output), 0))
            {
                return false;
            }
        }
        return true;
    }

    template <typename TLeft, typename TRight> bool Concurrent(TLeft left, TRight right)
    {
        std::latch start{1};
        auto a = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                left();
            });
        auto b = ExecutionWorker::Start(
            [&](std::stop_token) noexcept
            {
                start.wait();
                right();
            });
        start.count_down();
        if (!a || !b)
        {
            return false;
        }
        const auto joinedA = a->Join();
        const auto joinedB = b->Join();
        return joinedA && joinedB;
    }

    bool TestConcurrentTransfers()
    {
        auto stream = ByteStream::Create(6);
        if (!stream)
        {
            return false;
        }
        const std::array first{Byte{1}, Byte{2}, Byte{3}};
        const std::array second{Byte{4}, Byte{5}, Byte{6}};
        ue::TResult<std::size_t> left{0U};
        ue::TResult<std::size_t> right{0U};
        if (!Concurrent([&]() noexcept { left = (*stream)->TryWrite(first); },
                        [&]() noexcept { right = (*stream)->TryWrite(second); }) ||
            !IsCount(left, 3) || !IsCount(right, 3))
        {
            return false;
        }
        std::array<Byte, 3> a{};
        std::array<Byte, 3> b{};
        if (!Concurrent([&]() noexcept { left = (*stream)->TryRead(a); },
                        [&]() noexcept { right = (*stream)->TryRead(b); }) ||
            !IsCount(left, 3) || !IsCount(right, 3) ||
            !((a == first && b == second) || (a == second && b == first)))
        {
            return false;
        }
        if (!IsCount((*stream)->TryWrite(first), 3) ||
            !Concurrent([&]() noexcept { left = (*stream)->TryRead(a); },
                        [&]() noexcept { right = (*stream)->TryWrite(second); }) ||
            !IsCount(left, 3) || !IsCount(right, 3) || a != first)
        {
            return false;
        }
        return Check(IsCount((*stream)->TryRead(b), 3) && b == second,
                     "Concurrent writers and readers preserve each admitted prefix");
    }

    bool TestCloseRace()
    {
        auto stream = ByteStream::Create(2);
        if (!stream)
        {
            return false;
        }
        const std::array input{Byte{1}, Byte{2}, Byte{3}};
        ue::TResult<std::size_t> written{0U};
        ue::TResult<bool> closed{false};
        if (!Concurrent([&]() noexcept { written = (*stream)->TryWrite(input); },
                        [&]() noexcept { closed = (*stream)->Close(); }) ||
            !closed || !*closed)
        {
            return false;
        }
        std::array output{Byte{99}, Byte{99}, Byte{99}};
        if (written)
        {
            if (*written != 2 || !IsCount((*stream)->TryRead(output), 2) ||
                output != std::array{Byte{1}, Byte{2}, Byte{99}})
            {
                return false;
            }
        }
        else if (!IsError(written, std::errc::broken_pipe))
        {
            return false;
        }
        return Check(IsCount((*stream)->TryRead(output), 0) &&
                         IsError((*stream)->TryWrite(input), std::errc::broken_pipe),
                     "Write and close have one legal linearization");
    }
} // namespace

int main()
{
    if (!TestBoundsAndClosure() || !Check(TestProgressiveModel(), "Progressive FIFO model") ||
        !TestConcurrentTransfers() || !TestCloseRace())
    {
        return EXIT_FAILURE;
    }
    std::cout << "Byte stream: OK\n";
    return EXIT_SUCCESS;
}
