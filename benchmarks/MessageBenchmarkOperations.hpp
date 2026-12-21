#pragma once

#include <ue/execution/MessageChannel.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace ue::benchmarks
{
    enum class EMessagePhase
    {
        Create,
        Send,
        Receive,
        Full,
        Empty,
        Closed,
        Reuse,
        Close
    };

    // Independent standard-library reference with the same bounded FIFO,
    // ownership, synchronization and error semantics.
    class ReferenceMessageChannel final
    {
    public:
        explicit ReferenceMessageChannel(std::size_t capacity);
        [[nodiscard]] std::size_t Capacity() const noexcept;
        [[nodiscard]] TResult<void> TrySend(std::unique_ptr<int>& message);
        [[nodiscard]] TResult<std::unique_ptr<int>> TryReceive();
        [[nodiscard]] TResult<bool> Close();

    private:
        std::vector<std::unique_ptr<int>> Slots_;
        std::mutex Mutex_;
        std::size_t Head_ = 0;
        std::size_t Size_ = 0;
        bool Closed_ = false;
    };

    using NativeMessageChannel = execution::TMessageChannel<int>;

    [[nodiscard]] TResult<std::unique_ptr<NativeMessageChannel>> TryCreateNativeMessage(
        std::size_t capacity) noexcept;

    struct SMessageState
    {
        std::unique_ptr<ReferenceMessageChannel> Standard;
        std::unique_ptr<NativeMessageChannel> Native;
        std::unique_ptr<int> Message;
        const int* Identity = nullptr;
    };

    void PrepareStandardMessage(EMessagePhase phase, SMessageState& state);
    void PrepareNativeMessage(EMessagePhase phase, SMessageState& state);
    [[nodiscard]] std::uint64_t RunStandardMessage(EMessagePhase phase, SMessageState& state);
    [[nodiscard]] std::uint64_t RunNativeMessage(EMessagePhase phase, SMessageState& state);
} // namespace ue::benchmarks
