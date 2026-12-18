#include "ConversionBenchmarkOperations.hpp"

#include <expected>
#include <system_error>

namespace ue::benchmarks
{
    TResult<information::Value> ConvertExactMilliseconds(const SMilliseconds& value)
    {
        if (value.Number % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return ConvertTruncatedMilliseconds(value);
    }

    TResult<information::Value> ConvertTruncatedMilliseconds(const SMilliseconds& value)
    {
        return information::Value::Make<SSeconds>(SSeconds{value.Number / 1000});
    }

    TResult<information::SConversionGuarantees> AssessMilliseconds(const SMilliseconds& value)
    {
        using information::EConversionPreservation;
        using information::EConversionReversibility;
        using information::SConversionGuarantees;

        if (value.Number % 1000 == 0)
        {
            return SConversionGuarantees{EConversionPreservation::Lossless,
                                         EConversionReversibility::Reversible};
        }

        return SConversionGuarantees{EConversionPreservation::Lossy,
                                     EConversionReversibility::Irreversible};
    }

    TResult<information::Value> ConvertExactMinutes(const SSeconds& value)
    {
        if (value.Number % 60 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return ConvertTruncatedMinutes(value);
    }

    TResult<information::Value> ConvertTruncatedMinutes(const SSeconds& value)
    {
        return information::Value::Make<SMinutes>(SMinutes{value.Number / 60});
    }

    TResult<information::SRepresentationComparison>
    CompareNativeRepresentations(const information::NativeRepresentation& source,
                                 const information::NativeRepresentation& target) noexcept
    {
        return information::CompareRepresentations(source, target);
    }

    TResult<void> CheckConversionRequirements(const information::NativeConversion& conversion,
                                              information::SConversionPolicy policy) noexcept
    {
        return conversion.CheckRequirements(policy);
    }

    TResult<information::SemanticValue>
    ExecuteConversion(const information::NativeConversion& conversion,
                      information::SemanticValueView source, information::SConversionPolicy policy)
    {
        return conversion.Convert(source, policy);
    }

    TResult<information::ECompatibility> AssessPath(const information::NativeRepresentation& source,
                                                    const information::NativeRepresentation& target,
                                                    information::ConversionPathView path,
                                                    information::SConversionPolicy policy) noexcept
    {
        return information::AssessConversionPath(source, target, path, policy);
    }

    TResult<information::SemanticValue> ExecuteManualSequence(
        const information::NativeConversion& first, const information::NativeConversion& second,
        information::SemanticValueView source, information::SConversionPolicy policy)
    {
        const auto intermediate = first.Convert(source, policy);

        if (!intermediate)
        {
            return std::unexpected(intermediate.error());
        }

        return second.Convert(intermediate->AsReadOnly(), policy);
    }

    TResult<information::SemanticValue>
    ExecuteChain(information::SemanticValueView source,
                 const information::NativeRepresentation& target,
                 information::ConversionPathView path, information::SConversionPolicy policy)
    {
        return information::ConvertChain(source, target, path, policy);
    }
} // namespace ue::benchmarks
