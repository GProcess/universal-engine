#include "RepresentationBenchmarkOperations.hpp"

#if defined(UE_REPRESENTATION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"

#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/ValueView.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace
{
    using ue::TResult;

    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValue;
    using ue::information::SemanticValueView;
    using ue::information::ValueView;

    using ue::benchmarks::BindSemanticView;
    using ue::benchmarks::CreatePercentageAssociation;
    using ue::benchmarks::EqualSemanticIdentities;
    using ue::benchmarks::MakeNativePercentage;
    using ue::benchmarks::MakeSemanticPercentage;
    using ue::benchmarks::MatchRepresentation;
    using ue::benchmarks::ParseSemanticIdentity;
    using ue::benchmarks::SPercentage;
    using ue::benchmarks::ValidateNativeRepresentation;
    using ue::benchmarks::ValidatePercentage;
    using ue::benchmarks::ValidateSemanticView;

#if defined(UE_REPRESENTATION_ALLOCATION_BENCHMARK)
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

    constexpr int ValidNumber = 25;
    constexpr int InvalidNumber = 125;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool MatchesOutcome(const TResult<void>& result, bool expectedSuccess)
    {
        if (expectedSuccess)
        {
            return result.has_value();
        }

        return !result && result.error() == std::make_error_code(std::errc::result_out_of_range);
    }

#if defined(UE_REPRESENTATION_ALLOCATION_BENCHMARK)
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

#if defined(UE_REPRESENTATION_ALLOCATION_BENCHMARK)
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

    RepresentationDescriptor MakeDescriptor()
    {
        const auto semanticType =
            SemanticTypeDescriptor::Create(
                SemanticTypeId::Parse("benchmark.custom_bounded_ratio").value(), {1, 0, 0})
                .value();

        return RepresentationDescriptor::Create(
                   RepresentationId::Parse("benchmark.custom_percentage_integer").value(),
                   {1, 0, 0}, semanticType)
            .value();
    }

    void BenchmarkIdentities()
    {
        constexpr std::string_view ShortText{"a.b"};
        constexpr std::string_view InvalidText{"example..invalid"};

        std::string longText{"example."};
        longText.append(128, 'a');

        const auto first = SemanticTypeId::Parse(longText).value();
        const auto second = SemanticTypeId::Parse(longText).value();

        Measure("Short semantic identity parsing", HeavyIterations,
                [&](std::size_t)
                {
                    const auto parsed = ParseSemanticIdentity(ShortText);

                    return parsed && parsed->Text() == ShortText;
                });

        Measure("Long semantic identity parsing", HeavyIterations,
                [&](std::size_t)
                {
                    const auto parsed = ParseSemanticIdentity(longText);

                    return parsed && parsed->Text() == longText;
                });

        Measure("Invalid semantic identity rejection", HeavyIterations,
                [&](std::size_t)
                {
                    const auto parsed = ParseSemanticIdentity(InvalidText);

                    return !parsed &&
                           parsed.error() == std::make_error_code(std::errc::invalid_argument);
                });

        Measure("Long semantic identity equality", LightIterations,
                [&](std::size_t) { return EqualSemanticIdentities(first, second); });
    }

    void BenchmarkAssociations()
    {
        const auto descriptor = MakeDescriptor();

        const auto association = CreatePercentageAssociation(descriptor).value();

        const SPercentage number{ValidNumber};
        const double incompatible = 25.0;

        const auto view = ValueView::Borrow(number);
        const auto incompatibleView = ValueView::Borrow(incompatible);

        Measure("Native association construction and destruction", HeavyIterations,
                [&](std::size_t)
                {
                    const auto created = CreatePercentageAssociation(descriptor);

                    return created && created->CanValidate() &&
                           created->Descriptor().Id() == descriptor.Id();
                });

        Measure("Native representation matching", LightIterations,
                [&](std::size_t) { return MatchRepresentation(association, view); });

        Measure("Native representation rejection", LightIterations,
                [&](std::size_t) { return !MatchRepresentation(association, incompatibleView); });

        Measure("Borrowed semantic binding", LightIterations,
                [&](std::size_t)
                {
                    const auto bound = BindSemanticView(association, view);

                    return bound && bound->Association() == &association &&
                           bound->NativeView().TryGet<SPercentage>() == &number;
                });
    }

    void BenchmarkValidation()
    {
        const auto descriptor = MakeDescriptor();

        const auto association = CreatePercentageAssociation(descriptor).value();

        const SPercentage numbers[]{{ValidNumber}, {InvalidNumber}};

        const ValueView nativeViews[]{ValueView::Borrow(numbers[0]), ValueView::Borrow(numbers[1])};

        const SemanticValueView semanticViews[]{
            SemanticValueView::Bind(association, nativeViews[0]).value(),
            SemanticValueView::Bind(association, nativeViews[1]).value()};

        Measure("Direct native content validation", LightIterations,
                [&](std::size_t i)
                {
                    const auto index = i % 2;

                    return MatchesOutcome(ValidatePercentage(numbers[index]), index == 0);
                });

        Measure("Erased native content validation", LightIterations,
                [&](std::size_t i)
                {
                    const auto index = i % 2;

                    return MatchesOutcome(
                        ValidateNativeRepresentation(association, nativeViews[index]), index == 0);
                });

        Measure("Semantic content validation", LightIterations,
                [&](std::size_t i)
                {
                    const auto index = i % 2;

                    return MatchesOutcome(ValidateSemanticView(semanticViews[index]), index == 0);
                });
    }

    void BenchmarkOwnership()
    {
        const auto descriptor = MakeDescriptor();

        const auto association = CreatePercentageAssociation(descriptor).value();

        Measure("Native ownership construction and destruction", HeavyIterations,
                [](std::size_t)
                {
                    const auto owner = MakeNativePercentage(ValidNumber);

                    const auto* native = owner.AsReadOnly().TryGet<SPercentage>();

                    return native != nullptr && native->Number == ValidNumber;
                });

        Measure("Semantic ownership construction and destruction", HeavyIterations,
                [&](std::size_t)
                {
                    const auto owner = MakeSemanticPercentage(association, ValidNumber);

                    if (!owner || owner->Association() != &association)
                    {
                        return false;
                    }

                    const auto* native = owner->AsReadOnly().NativeView().TryGet<SPercentage>();

                    return native != nullptr && native->Number == ValidNumber;
                });
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_REPRESENTATION_ALLOCATION_BENCHMARK)
        std::cout << "Universal Engine Representation Allocation Benchmarks\n";

        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Representation Timing Benchmarks\n"
                  << "Samples: " << SampleCount << '\n';
#endif

        std::cout << "Native string size: " << sizeof(std::string) << " bytes\n"
                  << "SemanticTypeId size: " << sizeof(SemanticTypeId) << " bytes\n"
                  << "NativeRepresentation size: " << sizeof(NativeRepresentation) << " bytes\n"
                  << "SemanticValueView size: " << sizeof(SemanticValueView) << " bytes\n"
                  << "SemanticValue size: " << sizeof(SemanticValue) << " bytes\n"
                  << "Custom percentage size: " << sizeof(SPercentage) << " bytes\n";

        BenchmarkIdentities();
        BenchmarkAssociations();
        BenchmarkValidation();
        BenchmarkOwnership();

        std::cout << "\nRepresentation benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
