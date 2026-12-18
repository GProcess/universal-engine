#include "InformationBenchmarkOperations.hpp"

#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <memory>
#include <ratio>
#include <stdexcept>
#include <string_view>

namespace
{
    using Clock = std::chrono::steady_clock;

    using ue::information::Value;
    using ue::information::ValueView;

    using ue::benchmarks::CloneErased;
    using ue::benchmarks::CloneNative;
    using ue::benchmarks::MakeErased;
    using ue::benchmarks::MakeNative;
    using ue::benchmarks::ReadErased;
    using ue::benchmarks::ReadNative;
    using ue::benchmarks::RejectErased;
    using ue::benchmarks::TransferErased;
    using ue::benchmarks::TransferNative;

    constexpr std::size_t SampleCount = 7;
    constexpr std::size_t InputCount = 256;

    constexpr std::size_t MicroIterations = 1'048'576;
    constexpr std::size_t OwnershipIterations = 131'072;

    constexpr int ReferenceValue = 42;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename OperationType>
    void Measure(std::string_view name, std::size_t iterations, std::uint64_t expectedChecksum,
                 OperationType operation)
    {
        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::size_t i = 0; i < iterations; ++i)
            {
                checksum += static_cast<std::uint64_t>(operation(i));
            }

            return checksum;
        };

        Require(runBatch() == expectedChecksum, "Unexpected warm-up checksum");

        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();

            const auto checksum = runBatch();

            const auto end = Clock::now();

            Require(checksum == expectedChecksum, "Unexpected measurement checksum");

            const std::chrono::duration<double, std::nano> elapsed = end - start;

            Require(elapsed.count() > 0.0, "Invalid measurement duration");

            sample = elapsed.count() / static_cast<double>(iterations);
        }

        std::cout << "\nBenchmark: " << name << '\n'
                  << "  Iterations per sample: " << iterations << '\n'
                  << "  Samples (ns/op):";

        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }

        std::cout << '\n';

        std::sort(samples.begin(), samples.end());

        std::cout << "  Minimum (ns/op): " << samples.front() << '\n'
                  << "  Median (ns/op): " << samples[SampleCount / 2] << '\n'
                  << "  Maximum (ns/op): " << samples.back() << '\n'
                  << "  Checksum per batch: " << expectedChecksum << '\n';
    }

    void BenchmarkViews()
    {
        std::array<int, InputCount> numbers{};
        std::array<ValueView, InputCount> views{};

        for (std::size_t i = 0; i < InputCount; ++i)
        {
            numbers[i] = static_cast<int>(i + 1);
            views[i] = ValueView::Borrow(numbers[i]);
        }

        constexpr std::uint64_t ExpectedChecksum =
            (MicroIterations / InputCount) * (InputCount * (InputCount + 1) / 2);

        static_assert(MicroIterations % InputCount == 0);

        Measure("Native typed read", MicroIterations, ExpectedChecksum,
                [&](std::size_t i) { return ReadNative(&numbers[i % InputCount]); });

        Measure("Erased typed read", MicroIterations, ExpectedChecksum,
                [&](std::size_t i) { return ReadErased(views[i % InputCount]); });

        Measure("Borrow and erased typed read", MicroIterations, ExpectedChecksum,
                [&](std::size_t i)
                { return ReadErased(ValueView::Borrow(numbers[i % InputCount])); });

        const double incompatible = 42.0;
        const auto incompatibleView = ValueView::Borrow(incompatible);

        Measure("Erased type rejection", MicroIterations, MicroIterations,
                [&](std::size_t) { return RejectErased(incompatibleView); });
    }

    void BenchmarkOwnership()
    {
        constexpr std::uint64_t ExpectedChecksum =
            OwnershipIterations * static_cast<std::uint64_t>(ReferenceValue);

        Measure("Native construction and destruction", OwnershipIterations, ExpectedChecksum,
                [](std::size_t)
                {
                    const auto owner = MakeNative(ReferenceValue);

                    return ReadNative(owner.get());
                });

        Measure("Erased construction and destruction", OwnershipIterations, ExpectedChecksum,
                [](std::size_t)
                {
                    const auto owner = MakeErased(ReferenceValue);

                    return ReadErased(owner.AsReadOnly());
                });

        const auto nativeOwner = MakeNative(ReferenceValue);
        const auto erasedOwner = MakeErased(ReferenceValue);

        Measure("Native clone and destruction", OwnershipIterations, ExpectedChecksum,
                [&](std::size_t)
                {
                    const auto cloned = CloneNative(nativeOwner);

                    return ReadNative(cloned.get());
                });

        Measure("Erased clone and destruction", OwnershipIterations, ExpectedChecksum,
                [&](std::size_t)
                {
                    const auto cloned = CloneErased(erasedOwner);

                    return ReadErased(cloned.AsReadOnly());
                });

        Require(ReadNative(nativeOwner.get()) == ReferenceValue &&
                    ReadErased(erasedOwner.AsReadOnly()) == ReferenceValue,
                "Cloning modified the original values");
    }

    void BenchmarkTransfers()
    {
        constexpr std::uint64_t ExpectedChecksum =
            MicroIterations * static_cast<std::uint64_t>(ReferenceValue);

        auto nativeSource = MakeNative(ReferenceValue);
        std::unique_ptr<int> nativeDestination;

        const auto* nativeAddress = nativeSource.get();

        Measure("Native ownership transfer round trip", MicroIterations, ExpectedChecksum,
                [&](std::size_t)
                {
                    TransferNative(nativeDestination, nativeSource);
                    TransferNative(nativeSource, nativeDestination);

                    return ReadNative(nativeSource.get());
                });

        Require(nativeSource.get() == nativeAddress && nativeDestination == nullptr,
                "Native transfer did not preserve ownership");

        auto erasedSource = MakeErased(ReferenceValue);
        Value erasedDestination;

        const auto* erasedAddress = erasedSource.AsReadOnly().TryGet<int>();

        Require(erasedAddress != nullptr, "Invalid erased source");

        Measure("Erased ownership transfer round trip", MicroIterations, ExpectedChecksum,
                [&](std::size_t)
                {
                    TransferErased(erasedDestination, erasedSource);
                    TransferErased(erasedSource, erasedDestination);

                    return ReadErased(erasedSource.AsReadOnly());
                });

        Require(erasedSource.AsReadOnly().TryGet<int>() == erasedAddress &&
                    !erasedDestination.HasValue(),
                "Erased transfer did not preserve ownership");
    }
} // namespace

int main()
{
    try
    {
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Information Benchmarks\n"
                  << "Samples: " << SampleCount << '\n'
                  << "ValueView size: " << sizeof(ValueView) << " bytes\n"
                  << "Value size: " << sizeof(Value) << " bytes\n"
                  << "Native owner size: " << sizeof(std::unique_ptr<int>) << " bytes\n";

        BenchmarkViews();
        BenchmarkOwnership();
        BenchmarkTransfers();

        std::cout << "\nInformation benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
