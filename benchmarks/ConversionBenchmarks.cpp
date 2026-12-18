#include "ConversionBenchmarkOperations.hpp"

#if defined(UE_CONVERSION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"

#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace
{
    using ue::TResult;

    using ue::information::ConversionDescriptor;
    using ue::information::ConversionId;
    using ue::information::ConversionPathView;
    using ue::information::ECompatibility;
    using ue::information::EConversionPreservation;
    using ue::information::EConversionReversibility;
    using ue::information::NativeConversion;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SConversionGuarantees;
    using ue::information::SConversionPolicy;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValue;
    using ue::information::SemanticValueView;
    using ue::information::Value;
    using ue::information::ValueView;

    using ue::benchmarks::AssessMilliseconds;
    using ue::benchmarks::AssessPath;
    using ue::benchmarks::CheckConversionRequirements;
    using ue::benchmarks::CompareNativeRepresentations;
    using ue::benchmarks::ConvertExactMilliseconds;
    using ue::benchmarks::ConvertExactMinutes;
    using ue::benchmarks::ConvertTruncatedMilliseconds;
    using ue::benchmarks::ConvertTruncatedMinutes;
    using ue::benchmarks::ExecuteChain;
    using ue::benchmarks::ExecuteConversion;
    using ue::benchmarks::ExecuteManualSequence;
    using ue::benchmarks::SMilliseconds;
    using ue::benchmarks::SMinutes;
    using ue::benchmarks::SSeconds;

#if defined(UE_CONVERSION_ALLOCATION_BENCHMARK)
    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;

    constexpr std::size_t LightIterations = 1'000;
    constexpr std::size_t HeavyIterations = 1'000;
#else
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t SampleCount = 7;

    constexpr std::size_t LightIterations = 1'048'576;
    constexpr std::size_t HeavyIterations = 131'072;
#endif

    constexpr std::size_t InputCount = 256;

    constexpr SConversionPolicy DefaultPolicy{};

    constexpr SConversionGuarantees ExactGuarantees{EConversionPreservation::Lossless,
                                                    EConversionReversibility::Reversible};

    constexpr SConversionGuarantees ConditionalGuarantees{EConversionPreservation::Conditional,
                                                          EConversionReversibility::Conditional};

    constexpr SConversionGuarantees LossyGuarantees{EConversionPreservation::Lossy,
                                                    EConversionReversibility::Irreversible};

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename ResultType> bool HasError(const TResult<ResultType>& result, std::errc error)
    {
        return !result && result.error() == std::make_error_code(error);
    }

#if defined(UE_CONVERSION_ALLOCATION_BENCHMARK)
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
#endif

    template <typename OperationType>
    void Measure(std::string_view name, std::size_t iterations, OperationType operation)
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

        Require(runBatch() == iterations, "Unexpected warm-up checksum");

        std::cout << "\nBenchmark: " << name << '\n' << "  Iterations: " << iterations << '\n';

#if defined(UE_CONVERSION_ALLOCATION_BENCHMARK)
        SAllocationStats stats{};
        std::uint64_t checksum = 0;

        {
            const AllocationScope scope{stats};

            checksum = runBatch();
        }

        Require(checksum == iterations, "Unexpected allocation benchmark checksum");

        std::cout << "  Allocations: " << stats.Allocations << '\n'
                  << "  Requested bytes: " << stats.RequestedBytes << '\n'
                  << "  Deallocations: " << stats.Deallocations << '\n';
#else
        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();

            const auto checksum = runBatch();

            const auto end = Clock::now();

            Require(checksum == iterations, "Unexpected timing benchmark checksum");

            const std::chrono::duration<double, std::nano> elapsed = end - start;

            Require(elapsed.count() > 0.0, "Invalid measurement duration");

            sample = elapsed.count() / static_cast<double>(iterations);
        }

        std::cout << "  Samples (ns/op):";

        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }

        std::cout << '\n';

        std::sort(samples.begin(), samples.end());

        std::cout << "  Minimum (ns/op): " << samples.front() << '\n'
                  << "  Median (ns/op): " << samples[SampleCount / 2] << '\n'
                  << "  Maximum (ns/op): " << samples.back() << '\n';
#endif

        std::cout << "  Checksum per batch: " << iterations << '\n';
    }

    template <typename ValueType>
    NativeRepresentation MakeAssociation(std::string_view representation)
    {
        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("benchmark.duration").value(), {1, 0, 0})
                                  .value();

        const auto descriptor =
            RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                             {1, 0, 0}, semantic)
                .value();

        return NativeRepresentation::Create<ValueType>(descriptor).value();
    }

    ConversionDescriptor MakeDefinition(std::string_view identity,
                                        const NativeRepresentation& source,
                                        const NativeRepresentation& target,
                                        SConversionGuarantees guarantees)
    {
        return ConversionDescriptor::Create(ConversionId::Parse(identity).value(), {1, 0, 0},
                                            source, target, guarantees)
            .value();
    }

    template <typename ValueType>
    bool MatchesNativeResult(const TResult<Value>& result, int expected)
    {
        if (!result)
        {
            return false;
        }

        const auto* native = result->AsReadOnly().TryGet<ValueType>();

        return native != nullptr && native->Number == expected;
    }

    template <typename ValueType>
    bool MatchesSemanticResult(const TResult<SemanticValue>& result,
                               const NativeRepresentation& association, int expected)
    {
        if (!result || result->Association() != &association)
        {
            return false;
        }

        const auto* native = result->AsReadOnly().NativeView().TryGet<ValueType>();

        return native != nullptr && native->Number == expected;
    }

    void BenchmarkConversions()
    {
        const auto milliseconds = MakeAssociation<SMilliseconds>("benchmark.milliseconds");

        const auto seconds = MakeAssociation<SSeconds>("benchmark.seconds");

        const auto minutes = MakeAssociation<SMinutes>("benchmark.minutes");

        const auto independent = milliseconds;

        const auto exact =
            NativeConversion::Create<SMilliseconds, SSeconds, ConvertExactMilliseconds>(
                MakeDefinition("benchmark.exact_milliseconds_to_seconds", milliseconds, seconds,
                               ExactGuarantees))
                .value();

        const auto conditional =
            NativeConversion::CreateAssessed<SMilliseconds, SSeconds, ConvertTruncatedMilliseconds,
                                             AssessMilliseconds>(
                MakeDefinition("benchmark.conditional_milliseconds_to_seconds", milliseconds,
                               seconds, ConditionalGuarantees))
                .value();

        const auto lossy =
            NativeConversion::Create<SMilliseconds, SSeconds, ConvertTruncatedMilliseconds>(
                MakeDefinition("benchmark.truncated_milliseconds_to_seconds", milliseconds, seconds,
                               LossyGuarantees))
                .value();

        const auto exactMinutes = NativeConversion::Create<SSeconds, SMinutes, ConvertExactMinutes>(
                                      MakeDefinition("benchmark.exact_seconds_to_minutes", seconds,
                                                     minutes, ExactGuarantees))
                                      .value();

        const auto lossyMinutes =
            NativeConversion::Create<SSeconds, SMinutes, ConvertTruncatedMinutes>(
                MakeDefinition("benchmark.truncated_seconds_to_minutes", seconds, minutes,
                               LossyGuarantees))
                .value();

        const std::array exactPath{std::cref(exact), std::cref(exactMinutes)};

        const std::array lossyPath{std::cref(exact), std::cref(lossyMinutes)};

        std::array<SMilliseconds, InputCount> exactInputs{};
        std::array<SMilliseconds, InputCount> fractionalInputs{};

        std::array<SemanticValueView, InputCount> exactViews{};
        std::array<SemanticValueView, InputCount> fractionalViews{};

        for (std::size_t i = 0; i < InputCount; ++i)
        {
            const auto number = static_cast<int>(i + 1);

            exactInputs[i].Number = number * 60000;

            fractionalInputs[i].Number = exactInputs[i].Number + 500;

            exactViews[i] =
                SemanticValueView::Bind(milliseconds, ValueView::Borrow(exactInputs[i])).value();

            fractionalViews[i] =
                SemanticValueView::Bind(milliseconds, ValueView::Borrow(fractionalInputs[i]))
                    .value();
        }

        Measure("Native representation comparison", LightIterations,
                [&](std::size_t i)
                {
                    const bool same = i % 2 == 0;

                    const auto& target = same ? milliseconds : independent;

                    const auto comparison = CompareNativeRepresentations(milliseconds, target);

                    return comparison && comparison->SameAssociation == same &&
                           comparison->HasMatchingMetadata() &&
                           comparison->DirectCompatibility ==
                               (same ? ECompatibility::Compatible : ECompatibility::Undetermined);
                });

        Measure("Conversion requirements", LightIterations, [&](std::size_t)
                { return CheckConversionRequirements(exact, DefaultPolicy).has_value(); });

        Measure("Direct native exact conversion", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto index = i % InputCount;

                    const auto result = ConvertExactMilliseconds(exactInputs[index]);

                    return MatchesNativeResult<SSeconds>(result, exactInputs[index].Number / 1000);
                });

        Measure("Dynamic exact conversion", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto index = i % InputCount;

                    const auto result = ExecuteConversion(exact, exactViews[index], DefaultPolicy);

                    return MatchesSemanticResult<SSeconds>(result, seconds,
                                                           exactInputs[index].Number / 1000);
                });

        Measure("Dynamic conditional conversion", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto index = i % InputCount;

                    const auto result =
                        ExecuteConversion(conditional, exactViews[index], DefaultPolicy);

                    return MatchesSemanticResult<SSeconds>(result, seconds,
                                                           exactInputs[index].Number / 1000);
                });

        Measure("Conditional conversion rejection", LightIterations,
                [&](std::size_t i)
                {
                    const auto result = ExecuteConversion(
                        conditional, fractionalViews[i % InputCount], DefaultPolicy);

                    return HasError(result, std::errc::operation_not_supported);
                });

        Measure("Declared loss rejection", LightIterations,
                [&](std::size_t i)
                {
                    const auto result =
                        ExecuteConversion(lossy, fractionalViews[i % InputCount], DefaultPolicy);

                    return HasError(result, std::errc::operation_not_supported);
                });

        Measure("Two-step path assessment", LightIterations,
                [&](std::size_t)
                {
                    const auto result = AssessPath(milliseconds, minutes, exactPath, DefaultPolicy);

                    return result && *result == ECompatibility::Adaptable;
                });

        Measure("Manual two-step conversion sequence", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto index = i % InputCount;

                    const auto result = ExecuteManualSequence(exact, exactMinutes,
                                                              exactViews[index], DefaultPolicy);

                    return MatchesSemanticResult<SMinutes>(result, minutes,
                                                           exactInputs[index].Number / 60000);
                });

        Measure("Composed two-step conversion chain", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto index = i % InputCount;

                    const auto result =
                        ExecuteChain(exactViews[index], minutes, exactPath, DefaultPolicy);

                    return MatchesSemanticResult<SMinutes>(result, minutes,
                                                           exactInputs[index].Number / 60000);
                });

        Measure("Conversion chain preflight rejection", LightIterations,
                [&](std::size_t i)
                {
                    const auto result =
                        ExecuteChain(exactViews[i % InputCount], minutes, lossyPath, DefaultPolicy);

                    return HasError(result, std::errc::operation_not_supported);
                });
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_CONVERSION_ALLOCATION_BENCHMARK)
        std::cout << "Universal Engine Conversion Allocation Benchmarks\n";

        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Conversion Timing Benchmarks\n"
                  << "Samples: " << SampleCount << '\n';
#endif

        std::cout << "Input count: " << InputCount << '\n'
                  << "ConversionDescriptor size: " << sizeof(ConversionDescriptor) << " bytes\n"
                  << "NativeConversion size: " << sizeof(NativeConversion) << " bytes\n"
                  << "ConversionPathView size: " << sizeof(ConversionPathView) << " bytes\n"
                  << "SConversionPolicy size: " << sizeof(SConversionPolicy) << " bytes\n"
                  << "SemanticValue size: " << sizeof(SemanticValue) << " bytes\n"
                  << "Milliseconds object size: " << sizeof(SMilliseconds) << " bytes\n"
                  << "Seconds object size: " << sizeof(SSeconds) << " bytes\n"
                  << "Minutes object size: " << sizeof(SMinutes) << " bytes\n";

        BenchmarkConversions();

        std::cout << "\nConversion benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
