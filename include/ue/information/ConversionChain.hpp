#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>

#include <expected>
#include <functional>
#include <span>
#include <system_error>
#include <utility>

namespace ue::information
{
    using ConversionPathView = std::span<const std::reference_wrapper<const NativeConversion>>;

    [[nodiscard]] inline TResult<ECompatibility>
    AssessConversionPath(const NativeRepresentation& source, const NativeRepresentation& target,
                         ConversionPathView path, SConversionPolicy policy = {}) noexcept
    {
        if (!source.HasValue() || !target.HasValue())
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (path.empty())
        {
            return ECompatibility::Undetermined;
        }

        const auto* expectedSource = &source;

        for (const auto& step : path)
        {
            const auto& conversion = step.get();

            if (!conversion.HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            const auto& descriptor = conversion.Descriptor();

            const auto* stepSource = descriptor.Source();
            const auto* stepTarget = descriptor.Target();

            if (!stepSource->HasValue() || !stepTarget->HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (stepSource != expectedSource)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            expectedSource = stepTarget;
        }

        if (expectedSource != &target)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        for (const auto& step : path)
        {
            const auto requirements = step.get().CheckRequirements(policy);

            if (!requirements)
            {
                return std::unexpected(requirements.error());
            }
        }

        return ECompatibility::Adaptable;
    }

    [[nodiscard]] inline TResult<SemanticValue> ConvertChain(SemanticValueView source,
                                                             const NativeRepresentation& target,
                                                             ConversionPathView path,
                                                             SConversionPolicy policy = {})
    {
        const auto* sourceDefinition = source.Association();

        if (path.empty() || sourceDefinition == nullptr ||
            !sourceDefinition->Matches(source.NativeView()))
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto assessment = AssessConversionPath(*sourceDefinition, target, path, policy);

        if (!assessment)
        {
            return std::unexpected(assessment.error());
        }

        if (*assessment != ECompatibility::Adaptable)
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        SemanticValue current;

        auto currentView = source;

        for (const auto& step : path)
        {
            auto converted = step.get().Convert(currentView, policy);

            if (!converted)
            {
                return std::unexpected(converted.error());
            }

            current = std::move(*converted);

            currentView = current.AsReadOnly();
        }

        return current;
    }
} // namespace ue::information
