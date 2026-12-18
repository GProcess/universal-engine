#pragma once

#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>

namespace ue::benchmarks
{
    struct SMilliseconds
    {
        int Number = 0;
    };

    struct SSeconds
    {
        int Number = 0;
    };

    struct SMinutes
    {
        int Number = 0;
    };

    [[nodiscard]] TResult<information::Value> ConvertExactMilliseconds(const SMilliseconds& value);

    [[nodiscard]] TResult<information::Value>
    ConvertTruncatedMilliseconds(const SMilliseconds& value);

    [[nodiscard]] TResult<information::SConversionGuarantees>
    AssessMilliseconds(const SMilliseconds& value);

    [[nodiscard]] TResult<information::Value> ConvertExactMinutes(const SSeconds& value);

    [[nodiscard]] TResult<information::Value> ConvertTruncatedMinutes(const SSeconds& value);

    [[nodiscard]] TResult<information::SRepresentationComparison>
    CompareNativeRepresentations(const information::NativeRepresentation& source,
                                 const information::NativeRepresentation& target) noexcept;

    [[nodiscard]] TResult<void>
    CheckConversionRequirements(const information::NativeConversion& conversion,
                                information::SConversionPolicy policy) noexcept;

    [[nodiscard]] TResult<information::SemanticValue>
    ExecuteConversion(const information::NativeConversion& conversion,
                      information::SemanticValueView source, information::SConversionPolicy policy);

    [[nodiscard]] TResult<information::ECompatibility>
    AssessPath(const information::NativeRepresentation& source,
               const information::NativeRepresentation& target,
               information::ConversionPathView path,
               information::SConversionPolicy policy) noexcept;

    [[nodiscard]] TResult<information::SemanticValue> ExecuteManualSequence(
        const information::NativeConversion& first, const information::NativeConversion& second,
        information::SemanticValueView source, information::SConversionPolicy policy);

    [[nodiscard]] TResult<information::SemanticValue>
    ExecuteChain(information::SemanticValueView source,
                 const information::NativeRepresentation& target,
                 information::ConversionPathView path, information::SConversionPolicy policy);
} // namespace ue::benchmarks
