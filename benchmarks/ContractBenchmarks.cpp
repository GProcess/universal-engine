#include "ContractBenchmarkOperations.hpp"

#if defined(UE_CONTRACT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"

#include <new> // IWYU pragma: keep
#else
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ratio>
#endif

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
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

    using ue::contract::ArgumentSequenceView;
    using ue::contract::ContractCondition;
    using ue::contract::ContractConditions;
    using ue::contract::ContractDeclarations;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractProperty;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contract::EConditionPhase;
    using ue::contract::EContractPropertyKind;
    using ue::contract::EInformationPresence;
    using ue::contract::EPropertyRequirement;
    using ue::contract::InformationRequirement;
    using ue::contract::SContractFacets;
    using ue::contract::SNamedArgument;

    using ue::information::ContractId;
    using ue::information::ContractPropertyId;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValueView;
    using ue::information::ValueView;

    using ue::benchmarks::CheckContractAssociations;
    using ue::benchmarks::CheckContractInputs;
    using ue::benchmarks::CheckContractProperties;
    using ue::benchmarks::CheckLength;
    using ue::benchmarks::CheckRange;
    using ue::benchmarks::ComposeContract;
    using ue::benchmarks::ValidateContractAfter;
    using ue::benchmarks::ValidateContractBefore;
    using ue::benchmarks::ValidateNativeAfter;
    using ue::benchmarks::ValidateNativeBefore;
    using ue::benchmarks::ValidateNumber;

#if defined(UE_CONTRACT_ALLOCATION_BENCHMARK)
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

    struct SRangeCase
    {
        int Start = 0;
        int End = 0;
        int Length = 0;
        int Negative = -1;
        int IncorrectLength = 0;
        std::array<SNamedArgument, 2> Inputs{};
        std::array<SNamedArgument, 2> UnknownInputs{};
        std::array<SNamedArgument, 2> NegativeInputs{};
        std::array<SNamedArgument, 2> InvertedInputs{};
        std::array<SNamedArgument, 1> Outputs{};
        std::array<SNamedArgument, 1> IncorrectOutputs{};
    };

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool HasError(const TResult<void>& result, std::errc error)
    {
        return !result && result.error() == std::make_error_code(error);
    }

#if defined(UE_CONTRACT_ALLOCATION_BENCHMARK)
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

#if defined(UE_CONTRACT_ALLOCATION_BENCHMARK)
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

        Require(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0,
                "Unexpected allocation in preconstructed contract workload");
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

    NativeRepresentation MakeRepresentation()
    {
        const auto semantic =
            SemanticTypeDescriptor::Create(SemanticTypeId::Parse("benchmark.range.number").value(),
                                           {1, 0, 0})
                .value();

        const auto descriptor =
            RepresentationDescriptor::Create(
                RepresentationId::Parse("benchmark.range.native_integer").value(), {1, 0, 0},
                semantic)
                .value();

        return NativeRepresentation::CreateValidated<int, ValidateNumber>(descriptor).value();
    }

    InformationRequirement MakeRequirement(std::string_view name,
                                           const NativeRepresentation& representation)
    {
        return InformationRequirement::Create(name, representation, EInformationPresence::Required)
            .value();
    }

    ContractProperty MakeProperty(EPropertyRequirement requirement)
    {
        return ContractProperty::Create(
                   ContractPropertyId::Parse("benchmark.success.exact_length").value(),
                   EContractPropertyKind::Guarantee, requirement)
            .value();
    }

    SNamedArgument Bind(std::string_view name, const NativeRepresentation& representation,
                        const int& number)
    {
        return {name, SemanticValueView::Bind(representation, ValueView::Borrow(number)).value()};
    }

    void BenchmarkContracts()
    {
        const auto representation = MakeRepresentation();

        const auto descriptor = ContractDescriptor::Create(
                                    ContractId::Parse("benchmark.range.length").value(), {1, 0, 0})
                                    .value();

        const auto signature =
            ContractSignature::Create(
                descriptor,
                {MakeRequirement("start", representation), MakeRequirement("end", representation)},
                {MakeRequirement("length", representation)})
                .value();

        const auto conditions =
            ContractConditions::Create(
                signature, {ContractCondition::Create("ordered_range",
                                                      EConditionPhase::Precondition, CheckRange)
                                .value(),
                            ContractCondition::Create("exact_length",
                                                      EConditionPhase::Postcondition, CheckLength)
                                .value()})
                .value();

        const auto supported =
            ContractDeclarations::Create(signature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireSupport)})
                .value();

        const auto enforced =
            ContractDeclarations::Create(signature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireEnforcement)})
                .value();

        const SContractFacets facets{.Conditions = std::cref(conditions),
                                     .Declarations = std::cref(supported)};

        const auto view = ContractView::Create(signature, facets).value();

        const auto enforcementView =
            ContractView::Create(signature, {.Conditions = std::cref(conditions),
                                             .Declarations = std::cref(enforced)})
                .value();

        std::array<SRangeCase, InputCount> cases{};

        for (std::size_t i = 0; i < cases.size(); ++i)
        {
            auto& current = cases[i];

            current.Start = static_cast<int>(i + 1);
            current.Length = static_cast<int>(i % 31 + 1);
            current.End = current.Start + current.Length;
            current.IncorrectLength = current.Length + 1;

            current.Inputs = {Bind("start", representation, current.Start),
                              Bind("end", representation, current.End)};

            current.UnknownInputs = current.Inputs;
            current.UnknownInputs[1].Name = "unknown";

            current.NegativeInputs = {Bind("start", representation, current.Negative),
                                      current.Inputs[1]};

            current.InvertedInputs = {Bind("start", representation, current.End),
                                      Bind("end", representation, current.Start)};

            current.Outputs = {Bind("length", representation, current.Length)};
            current.IncorrectOutputs = {Bind("length", representation, current.IncorrectLength)};
        }

        Measure("Contract view composition", LightIterations,
                [&](std::size_t)
                {
                    const auto result = ComposeContract(signature, facets);

                    return result && &result->Signature() == &signature &&
                           result->Conditions() == &conditions &&
                           result->Declarations() == &supported;
                });

        Measure("Contract association inspection", LightIterations,
                [&](std::size_t) { return CheckContractAssociations(view).has_value(); });

        Measure(
            "Input structure validation", LightIterations, [&](std::size_t i)
            { return CheckContractInputs(signature, cases[i % InputCount].Inputs).has_value(); });

        Measure("Unknown input rejection", LightIterations,
                [&](std::size_t i)
                {
                    return HasError(
                        CheckContractInputs(signature, cases[i % InputCount].UnknownInputs),
                        std::errc::invalid_argument);
                });

        Measure("Missing input rejection", LightIterations,
                [&](std::size_t i)
                {
                    const ArgumentSequenceView inputs{cases[i % InputCount].Inputs};

                    return HasError(CheckContractInputs(signature, inputs.first(1)),
                                    std::errc::invalid_argument);
                });

        Measure("Direct native before validation", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto& current = cases[i % InputCount];

                    return ValidateNativeBefore(current.Start, current.End).has_value();
                });

        Measure("Composed dynamic before validation", HeavyIterations, [&](std::size_t i)
                { return ValidateContractBefore(view, cases[i % InputCount].Inputs).has_value(); });

        Measure(
            "Direct native after validation", HeavyIterations,
            [&](std::size_t i)
            {
                const auto& current = cases[i % InputCount];

                return ValidateNativeAfter(current.Start, current.End, current.Length).has_value();
            });

        Measure("Composed dynamic after validation", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto& current = cases[i % InputCount];

                    return ValidateContractAfter(view, current.Inputs, current.Outputs).has_value();
                });

        Measure("Representation content rejection", HeavyIterations,
                [&](std::size_t i)
                {
                    return HasError(
                        ValidateContractBefore(view, cases[i % InputCount].NegativeInputs),
                        std::errc::result_out_of_range);
                });

        Measure("Relational precondition rejection", HeavyIterations,
                [&](std::size_t i)
                {
                    return HasError(
                        ValidateContractBefore(view, cases[i % InputCount].InvertedInputs),
                        std::errc::result_out_of_range);
                });

        Measure("Relational postcondition rejection", HeavyIterations,
                [&](std::size_t i)
                {
                    const auto& current = cases[i % InputCount];

                    return HasError(
                        ValidateContractAfter(view, current.Inputs, current.IncorrectOutputs),
                        std::errc::result_out_of_range);
                });

        Measure("Mandatory property acceptance", LightIterations,
                [&](std::size_t) { return CheckContractProperties(view).has_value(); });

        Measure("Mandatory enforcement rejection", LightIterations,
                [&](std::size_t)
                {
                    return HasError(CheckContractProperties(enforcementView),
                                    std::errc::operation_not_supported);
                });
    }
} // namespace

int main()
{
    try
    {
#if defined(UE_CONTRACT_ALLOCATION_BENCHMARK)
        std::cout << "Universal Engine Contract Allocation Benchmarks\n";

        ValidateInstrumentation();
#else
        std::cout << std::fixed << std::setprecision(3)
                  << "Universal Engine Contract Timing Benchmarks\n"
                  << "Samples: " << SampleCount << '\n';
#endif

        std::cout << "Input count: " << InputCount << '\n'
                  << "ContractView size: " << sizeof(ContractView) << " bytes\n"
                  << "ContractSignature size: " << sizeof(ContractSignature) << " bytes\n"
                  << "ContractConditions size: " << sizeof(ContractConditions) << " bytes\n"
                  << "ContractDeclarations size: " << sizeof(ContractDeclarations) << " bytes\n"
                  << "SNamedArgument size: " << sizeof(SNamedArgument) << " bytes\n"
                  << "SRangeCase size: " << sizeof(SRangeCase) << " bytes\n";

        BenchmarkContracts();

        std::cout << "\nContract benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
