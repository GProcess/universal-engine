#include "AllocationTracking.hpp"
#include "InformationBenchmarkOperations.hpp"

#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <new> // IWYU pragma: keep
#include <stdexcept>
#include <string_view>

namespace
{
    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;

    using ue::benchmarks::CloneErased;
    using ue::benchmarks::CloneNative;
    using ue::benchmarks::MakeErased;
    using ue::benchmarks::MakeNative;
    using ue::benchmarks::ReadErased;
    using ue::benchmarks::ReadNative;
    using ue::benchmarks::RejectErased;
    using ue::benchmarks::TransferErased;
    using ue::benchmarks::TransferNative;

    using ue::information::Value;
    using ue::information::ValueView;

    constexpr std::size_t Iterations = 1'000;
    constexpr int ReferenceValue = 42;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void ValidateInstrumentation()
    {
        SAllocationStats stats{};

        {
            const AllocationScope scope{stats};

            void* first = ::operator new(32);
            void* second = ::operator new[](64);

            ::operator delete[](second);
            ::operator delete(first);
        }

        Require(stats.Allocations == 2 && stats.RequestedBytes == 96 && stats.Deallocations == 2,
                "Allocation instrumentation validation failed");

        std::cout << "Allocation instrumentation: OK\n";
    }

    template <typename OperationType>
    void Measure(std::string_view name, std::uint64_t expectedValue, OperationType operation)
    {
        Require(static_cast<std::uint64_t>(operation()) == expectedValue,
                "Unexpected warm-up value");

        SAllocationStats stats{};
        std::uint64_t checksum = 0;

        {
            const AllocationScope scope{stats};

            for (std::size_t i = 0; i < Iterations; ++i)
            {
                checksum += static_cast<std::uint64_t>(operation());
            }
        }

        Require(checksum == expectedValue * Iterations, "Unexpected allocation benchmark checksum");

        std::cout << "\nBenchmark: " << name << '\n'
                  << "  Iterations: " << Iterations << '\n'
                  << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n'
                  << "  Checksum: " << checksum << '\n';
    }

    void BenchmarkViews()
    {
        const int number = ReferenceValue;
        const auto view = ValueView::Borrow(number);

        Measure("Native typed read", ReferenceValue, [&]() { return ReadNative(&number); });

        Measure("Erased typed read", ReferenceValue, [&]() { return ReadErased(view); });

        Measure("Borrow and erased typed read", ReferenceValue,
                [&]() { return ReadErased(ValueView::Borrow(number)); });

        const double incompatible = 42.0;
        const auto incompatibleView = ValueView::Borrow(incompatible);

        Measure("Erased type rejection", 1, [&]() { return RejectErased(incompatibleView); });
    }

    void BenchmarkOwnership()
    {
        Measure("Native construction and destruction", ReferenceValue,
                []()
                {
                    const auto owner = MakeNative(ReferenceValue);

                    return ReadNative(owner.get());
                });

        Measure("Erased construction and destruction", ReferenceValue,
                []()
                {
                    const auto owner = MakeErased(ReferenceValue);

                    return ReadErased(owner.AsReadOnly());
                });

        const auto nativeOwner = MakeNative(ReferenceValue);
        const auto erasedOwner = MakeErased(ReferenceValue);

        Measure("Native clone and destruction", ReferenceValue,
                [&]()
                {
                    const auto cloned = CloneNative(nativeOwner);

                    return ReadNative(cloned.get());
                });

        Measure("Erased clone and destruction", ReferenceValue,
                [&]()
                {
                    const auto cloned = CloneErased(erasedOwner);

                    return ReadErased(cloned.AsReadOnly());
                });
    }

    void BenchmarkTransfers()
    {
        auto nativeSource = MakeNative(ReferenceValue);
        std::unique_ptr<int> nativeDestination;

        const auto* nativeAddress = nativeSource.get();

        Measure("Native ownership transfer round trip", ReferenceValue,
                [&]()
                {
                    TransferNative(nativeDestination, nativeSource);
                    TransferNative(nativeSource, nativeDestination);

                    return ReadNative(nativeSource.get());
                });

        Require(nativeSource.get() == nativeAddress && nativeDestination == nullptr,
                "Native ownership transfer failed");

        auto erasedSource = MakeErased(ReferenceValue);
        Value erasedDestination;

        const auto* erasedAddress = erasedSource.AsReadOnly().TryGet<int>();

        Require(erasedAddress != nullptr, "Invalid erased source");

        Measure("Erased ownership transfer round trip", ReferenceValue,
                [&]()
                {
                    TransferErased(erasedDestination, erasedSource);
                    TransferErased(erasedSource, erasedDestination);

                    return ReadErased(erasedSource.AsReadOnly());
                });

        Require(erasedSource.AsReadOnly().TryGet<int>() == erasedAddress &&
                    !erasedDestination.HasValue(),
                "Erased ownership transfer failed");
    }
} // namespace

int main()
{
    try
    {
        std::cout << "Universal Engine Information Allocation Benchmarks\n"
                  << "Native int size: " << sizeof(int) << " bytes\n";

        ValidateInstrumentation();

        BenchmarkViews();
        BenchmarkOwnership();
        BenchmarkTransfers();

        std::cout << "\nInformation allocation benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
