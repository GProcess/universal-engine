#pragma once

#include <ue/execution/ByteStream.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace ue::benchmarks
{
    // Independent fixed vector/mutex reference. Uses count and modular
    // indexing rather than the native head/tail implementation.
    class ReferenceByteStream final
    {
    public:
        explicit ReferenceByteStream(std::size_t capacity);
        [[nodiscard]] TResult<std::size_t> TryWrite(std::span<const std::byte> input);
        [[nodiscard]] TResult<std::size_t> TryRead(std::span<std::byte> output);
        [[nodiscard]] TResult<bool> Close();

    private:
        std::vector<std::byte> Bytes_;
        std::mutex Mutex_;
        std::size_t Head_ = 0;
        std::size_t Count_ = 0;
        bool Closed_ = false;
    };

    enum class EStreamPhase
    {
        Create,
        Write,
        Read,
        PartialWrite,
        PartialRead,
        Full,
        Empty,
        Close,
        ClosedWrite,
        Eof,
        ReuseSmall,
        ReuseLarge
    };

    inline constexpr std::size_t StreamCapacity = 4096;
    inline constexpr std::size_t StreamSmallChunk = 64;
    inline constexpr std::size_t StreamLargeChunk = 3000;

    struct SStreamState
    {
        std::unique_ptr<ReferenceByteStream> Standard;
        std::unique_ptr<execution::ByteStream> Native;
        std::array<std::byte, StreamCapacity> Input{};
        std::array<std::byte, StreamCapacity> Output{};
    };

    [[nodiscard]] TResult<std::unique_ptr<execution::ByteStream>>
    TryCreateNativeStream(std::size_t capacity) noexcept;

    void PrepareStandardStream(EStreamPhase phase, SStreamState& state);
    void PrepareNativeStream(EStreamPhase phase, SStreamState& state);
    [[nodiscard]] std::uint64_t RunStandardStream(EStreamPhase phase, SStreamState& state);
    [[nodiscard]] std::uint64_t RunNativeStream(EStreamPhase phase, SStreamState& state);
    [[nodiscard]] std::size_t StreamTransferredBytes(EStreamPhase phase) noexcept;
} // namespace ue::benchmarks
