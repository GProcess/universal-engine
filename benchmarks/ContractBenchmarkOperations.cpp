#include "ContractBenchmarkOperations.hpp"

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/foundation/Result.hpp>

#include <cstdint>
#include <expected>
#include <system_error>

namespace ue::benchmarks
{
    namespace
    {
        TResult<void> CheckOrdered(int start, int end)
        {
            if (start > end)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return {};
        }

        TResult<void> CheckExactLength(int start, int end, int length)
        {
            if (static_cast<std::int64_t>(end) - static_cast<std::int64_t>(start) != length)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return {};
        }

        const int* ReadNumber(const contract::SNamedArgument* argument) noexcept
        {
            return argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<int>();
        }
    } // namespace

    TResult<void> ValidateNumber(const int& number)
    {
        if (number < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> CheckRange(const contract::SConditionContext& context)
    {
        const auto* start = ReadNumber(context.FindInput("start"));
        const auto* end = ReadNumber(context.FindInput("end"));

        if (start == nullptr || end == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        return CheckOrdered(*start, *end);
    }

    TResult<void> CheckLength(const contract::SConditionContext& context)
    {
        const auto* start = ReadNumber(context.FindInput("start"));
        const auto* end = ReadNumber(context.FindInput("end"));
        const auto* length = ReadNumber(context.FindOutput("length"));

        if (start == nullptr || end == nullptr || length == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        return CheckExactLength(*start, *end, *length);
    }

    TResult<void> ValidateNativeBefore(int start, int end)
    {
        const auto first = ValidateNumber(start);

        if (!first)
        {
            return first;
        }

        const auto second = ValidateNumber(end);

        if (!second)
        {
            return second;
        }

        return CheckOrdered(start, end);
    }

    TResult<void> ValidateNativeAfter(int start, int end, int length)
    {
        const auto first = ValidateNumber(start);

        if (!first)
        {
            return first;
        }

        const auto second = ValidateNumber(end);

        if (!second)
        {
            return second;
        }

        const auto third = ValidateNumber(length);

        if (!third)
        {
            return third;
        }

        return CheckExactLength(start, end, length);
    }

    TResult<contract::SPropertyAssessment>
    AssessRange(const contract::ContractDescriptor& descriptor,
                const contract::ContractProperty& property)
    {
        if (descriptor.Id().Text() == "benchmark.range.length" && descriptor.Version().Major == 1 &&
            descriptor.Version().Minor == 0 && descriptor.Version().Patch == 0 &&
            property.Kind() == contract::EContractPropertyKind::Guarantee &&
            property.Id().Text() == "benchmark.success.exact_length")
        {
            return contract::SPropertyAssessment{.Supported = true};
        }

        return contract::SPropertyAssessment{};
    }

    TResult<contract::ContractView> ComposeContract(const contract::ContractSignature& signature,
                                                    contract::SContractFacets facets) noexcept
    {
        return contract::ContractView::Create(signature, facets);
    }

    TResult<void> CheckContractAssociations(contract::ContractView view) noexcept
    {
        return view.CheckAssociations();
    }

    TResult<void> CheckContractInputs(const contract::ContractSignature& signature,
                                      contract::ArgumentSequenceView inputs) noexcept
    {
        return contract::CheckInputs(signature, inputs, {.RequireContentValidation = true});
    }

    TResult<void> ValidateContractBefore(contract::ContractView view,
                                         contract::ArgumentSequenceView inputs)
    {
        return view.ValidateBefore(inputs, {.RequireContentValidation = true});
    }

    TResult<void> ValidateContractAfter(contract::ContractView view,
                                        contract::ArgumentSequenceView inputs,
                                        contract::ArgumentSequenceView outputs)
    {
        return view.ValidateAfter(inputs, outputs, {.RequireContentValidation = true});
    }

    TResult<void> CheckContractProperties(contract::ContractView view)
    {
        return view.CheckMandatoryProperties(AssessRange);
    }
} // namespace ue::benchmarks
