#include <ue/execution/FlowControl.hpp>

#if defined(UE_FLOW_CONTROL_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#include <new> // IWYU pragma: keep
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <mutex>
#include <ratio>
#include <stdexcept>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
    using namespace ue::execution;
    using Byte = std::byte;
    constexpr std::size_t Iterations = 2048;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    // Independent capacity-one reference with a standard predicate wait.
    // The prepared ready pair exchanges one owner or value and notifies.
    template <typename T> class TReferenceSlot final
    {
    public:
        bool Send(T& value, bool wait)
        {
            std::unique_lock lock{Mutex_};
            if (wait)
            {
                Condition_.wait(lock, [&]() { return !Full_; });
            }
            else if (Full_)
            {
                return false;
            }
            Slot_ = std::move(value);
            Full_ = true;
            if (wait)
            {
                Condition_.notify_all();
            }
            return true;
        }

        bool Receive(T& value, bool wait)
        {
            std::unique_lock lock{Mutex_};
            if (wait)
            {
                Condition_.wait(lock, [&]() { return Full_; });
            }
            else if (!Full_)
            {
                return false;
            }
            value = std::move(Slot_);
            Full_ = false;
            if (wait)
            {
                Condition_.notify_all();
            }
            return true;
        }

    private:
        T Slot_{};
        std::mutex Mutex_;
        std::condition_variable_any Condition_;
        bool Full_ = false;
    };

    template <typename TRun> void Measure(std::string_view label, TRun run, bool noAllocation)
    {
        Require(run(), "Warm-up failed");
        std::cout << "\nBenchmark: " << label << '\n';
#if defined(UE_FLOW_CONTROL_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            for (std::size_t i = 0; i < Iterations; ++i)
            {
                Require(run(), "Allocation workload failed");
            }
        }
        if (noAllocation)
        {
            Require(stats.Allocations == 0, "Prepared path allocated");
        }
        std::cout << "Allocations (calling thread): " << stats.Allocations << '\n'
                  << "Requested bytes (calling thread): " << stats.RequestedBytes << '\n';
#else
        static_cast<void>(noAllocation);
        std::array<double, 7> samples{};
        for (auto& sample : samples)
        {
            const auto start = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i < Iterations; ++i)
            {
                Require(run(), "Timing workload failed");
            }
            const auto end = std::chrono::steady_clock::now();
            const std::chrono::duration<double, std::nano> elapsed = end - start;
            Require(elapsed.count() > 0.0, "Invalid duration");
            sample = elapsed.count() / static_cast<double>(Iterations);
        }
        std::sort(samples.begin(), samples.end());
        std::cout << "Median (ns/path): " << samples[3] << '\n'
                  << "Minimum (ns/path): " << samples.front() << '\n'
                  << "Maximum (ns/path): " << samples.back() << '\n';
#endif
        std::cout << "Iterations: " << Iterations << '\n';
    }

    void Messages()
    {
        TReferenceSlot<std::unique_ptr<int>> standard;
        auto value = std::make_unique<int>(7);
        const auto* identity = value.get();
        for (const bool wait : {false, true})
        {
            Measure(wait ? "Standard message wait-ready" : "Standard message direct",
                    [&]()
                    {
                        return standard.Send(value, wait) && !value &&
                               standard.Receive(value, wait) && value.get() == identity;
                    },
                    false);
        }
        auto direct = TMessageChannel<int>::Create(1);
        auto optional = TWaitingMessageChannel<int>::Create(1);
        Require(direct && optional, "Message creation failed");
        Measure("Message direct",
                [&]()
                {
                    if (!(*direct)->TrySend(value) || value)
                    {
                        return false;
                    }
                    auto result = (*direct)->TryReceive();
                    if (!result)
                    {
                        return false;
                    }
                    value = std::move(*result);
                    return value.get() == identity;
                },
                true);
        Measure("Message wait-ready",
                [&]()
                {
                    if (!(*optional)->Send(value, {}, {}) || value)
                    {
                        return false;
                    }
                    auto result = (*optional)->Receive({}, {});
                    if (!result)
                    {
                        return false;
                    }
                    value = std::move(*result);
                    return value.get() == identity;
                },
                true);
    }

    void Events()
    {
        TReferenceSlot<std::shared_ptr<const int>> standard;
        const auto event = std::make_shared<const int>(7);
        for (const bool wait : {false, true})
        {
            Measure(wait ? "Standard event wait-ready" : "Standard event direct",
                    [&]()
                    {
                        auto copy = event;
                        return standard.Send(copy, wait) && standard.Receive(copy, wait) &&
                               copy.get() == event.get();
                    },
                    false);
        }
        auto direct = TEventSource<int>::Create(1, 1);
        auto optional = TWaitingEventSource<int>::Create(1, 1);
        Require(direct && optional, "Event creation failed");
        const auto a = (*direct)->Subscribe();
        const auto b = (*optional)->Subscribe();
        Require(a && b, "Subscription failed");
        Measure("Event direct",
                [&]()
                {
                    const auto count = (*direct)->TryPublish(event);
                    const auto result = (*direct)->TryReceive(*a);
                    return count && *count == 1 && result && result->get() == event.get();
                },
                true);
        Measure("Event wait-ready",
                [&]()
                {
                    const auto count = (*optional)->Publish(event, {}, {});
                    const auto result = (*optional)->Receive(*b, {}, {});
                    return count && *count == 1 && result && result->get() == event.get();
                },
                true);
    }

    void Streams()
    {
        TReferenceSlot<Byte> standard;
        for (const bool wait : {false, true})
        {
            Measure(wait ? "Standard stream wait-ready" : "Standard stream direct",
                    [&]()
                    {
                        Byte input{7};
                        Byte output{};
                        return standard.Send(input, wait) && standard.Receive(output, wait) &&
                               output == Byte{7};
                    },
                    false);
        }
        auto direct = ByteStream::Create(1);
        auto optional = WaitingByteStream::Create(1);
        Require(direct && optional, "Stream creation failed");
        const std::array input{Byte{7}};
        std::array<Byte, 1> output{};
        Measure("Stream direct",
                [&]()
                {
                    const auto count = (*direct)->TryWrite(input);
                    const auto result = (*direct)->TryRead(output);
                    return count && *count == 1 && result && *result == 1 && output == input;
                },
                true);
        Measure("Stream wait-ready",
                [&]()
                {
                    const auto count = (*optional)->Write(input, {}, {});
                    const auto result = (*optional)->Read(output, {}, {});
                    return count && *count == 1 && result && *result == 1 && output == input;
                },
                true);
        const OptionalDeadline expired{Deadline::min()};
        Measure("Stream expired empty",
                [&]()
                {
                    const auto result = (*optional)->Read(output, {}, expired);
                    return !result && result.error() == std::errc::timed_out;
                },
                true);
        std::stop_source stop;
        static_cast<void>(stop.request_stop());
        Measure("Stream cancelled empty",
                [&]()
                {
                    const auto result = (*optional)->Read(output, stop.get_token(), {});
                    return !result && result.error() == std::errc::operation_canceled;
                },
                true);
        Measure("Stream composed ready",
                [&]()
                {
                    const auto count = (*optional)->WriteAll(input, {}, {});
                    const auto read = (*optional)->ReadAll(output, {}, {});
                    return count.Stop == ETransferStop::Completed && count.Transferred == 1 &&
                           read.Stop == ETransferStop::Completed && read.Transferred == 1 &&
                           output == input;
                },
                true);
    }

#if defined(UE_FLOW_CONTROL_ALLOCATION_BENCHMARK)
    template <typename TCreate> void Creation(std::string_view label, TCreate create)
    {
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            const auto result = create();
            Require(result.has_value(), "Creation failed");
        }
        Require(stats.Allocations != 0 && stats.Allocations == stats.Deallocations,
                "Creation allocation balance failed");
        std::cout << label << " creation allocations: " << stats.Allocations << '\n'
                  << "Creation requested bytes: " << stats.RequestedBytes << '\n';
    }
#endif
} // namespace

int main()
{
    try
    {
#if defined(UE_FLOW_CONTROL_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope scope{control};
            void* allocation = ::operator new(32);
            ::operator delete(allocation);
        }
        Require(control.Allocations == 1 && control.Deallocations == 1 &&
                    control.RequestedBytes == 32,
                "Allocation positive control failed");
        Creation("Direct message", []() { return TMessageChannel<int>::Create(1); });
        Creation("Waiting message", []() { return TWaitingMessageChannel<int>::Create(1); });
        Creation("Direct event", []() { return TEventSource<int>::Create(1, 1); });
        Creation("Waiting event", []() { return TWaitingEventSource<int>::Create(1, 1); });
        Creation("Direct stream", []() { return ByteStream::Create(1); });
        Creation("Waiting stream", []() { return WaitingByteStream::Create(1); });
#endif
        Messages();
        Events();
        Streams();
        std::cout << "\nFlow control benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Flow control benchmark failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
