#pragma once

#include <ue/foundation/Result.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <expected>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <span>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::execution
{
    class WaitingByteStream;

    // Optional bounded native byte stream. The owner ends all concurrent use
    // before destruction. Caller buffers must remain valid during the call.
    class ByteStream final
    {
    public:
        ByteStream(const ByteStream&) = delete;
        ByteStream& operator=(const ByteStream&) = delete;
        ByteStream(ByteStream&&) = delete;
        ByteStream& operator=(ByteStream&&) = delete;
        ~ByteStream() = default;

        [[nodiscard]] static TResult<std::unique_ptr<ByteStream>>
        Create(std::size_t capacity) noexcept
        {
            if (capacity == 0)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            if (capacity > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()))
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            try
            {
                return std::unique_ptr<ByteStream>{new ByteStream(capacity)};
            }
            catch (const std::length_error&)
            {
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        [[nodiscard]] std::size_t Capacity() const noexcept
        {
            return Bytes_.size();
        }

        // Admits a nonempty prefix. Failure admits no bytes.
        [[nodiscard]] TResult<std::size_t> TryWrite(std::span<const std::byte> input) noexcept
        {
            if (input.empty())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            try
            {
                const std::lock_guard lock{Mutex_};
                return WriteLocked(input);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        // Writes only the returned prefix of output. Success with zero bytes
        // means permanent end of stream, never temporary unavailability.
        [[nodiscard]] TResult<std::size_t> TryRead(std::span<std::byte> output) noexcept
        {
            if (output.empty())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            try
            {
                const std::lock_guard lock{Mutex_};
                return ReadLocked(output);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

        // Permanent write closure. Readers may drain all admitted bytes.
        [[nodiscard]] TResult<bool> Close() noexcept
        {
            try
            {
                const std::lock_guard lock{Mutex_};
                return !std::exchange(Closed_, true);
            }
            catch (const std::system_error& error)
            {
                return std::unexpected(error.code());
            }
        }

    private:
        friend class WaitingByteStream;

        [[nodiscard]] TResult<std::size_t> WriteLocked(std::span<const std::byte> input) noexcept
        {
            if (Closed_)
            {
                return std::unexpected(std::make_error_code(std::errc::broken_pipe));
            }
            if (Count_ == Capacity())
            {
                return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
            }
            const auto count = std::min(input.size(), Capacity() - Count_);
            const auto first = std::min(count, Capacity() - Tail_);
            const auto second = count - first;
            std::memcpy(Bytes_.data() + Tail_, input.data(), first);
            if (second != 0)
            {
                std::memcpy(Bytes_.data(), input.data() + first, second);
            }
            Tail_ = first == Capacity() - Tail_ ? second : Tail_ + first;
            Count_ += count;
            return count;
        }

        [[nodiscard]] TResult<std::size_t> ReadLocked(std::span<std::byte> output) noexcept
        {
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
            const auto first = std::min(count, Capacity() - Head_);
            const auto second = count - first;
            std::memcpy(output.data(), Bytes_.data() + Head_, first);
            if (second != 0)
            {
                std::memcpy(output.data() + first, Bytes_.data(), second);
            }
            Head_ = first == Capacity() - Head_ ? second : Head_ + first;
            Count_ -= count;
            return count;
        }

        explicit ByteStream(std::size_t capacity) : Bytes_(capacity)
        {
        }

        std::vector<std::byte> Bytes_;
        std::mutex Mutex_;
        std::size_t Head_ = 0;
        std::size_t Tail_ = 0;
        std::size_t Count_ = 0;
        bool Closed_ = false;
    };
} // namespace ue::execution
