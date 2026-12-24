#pragma once

#include <ue/contract/ContractView.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <typeinfo>

namespace ue::contract::detail
{
    enum class EScalarProfile
    {
        Unsupported,
        Scalar,
        ProtectedScalar
    };

    // Structural profile only. The caller must first check the live contract associations.
    // This does not establish semantic compatibility or authorize any effect.
    [[nodiscard]] inline EScalarProfile ClassifyScalarProfile(ContractView view) noexcept
    {
        const auto inputs = view.Signature().Inputs();
        const auto outputs = view.Signature().Outputs();
        if (inputs.size() != 1 || outputs.size() != 1)
            return EScalarProfile::Unsupported;
        const auto scalar = [](const InformationRequirement& requirement, std::string_view name)
        {
            const auto* representation = requirement.Representation();
            return requirement.Name() == name && requirement.IsRequired() && representation &&
                   representation->NativeType() &&
                   *representation->NativeType() == typeid(std::uint64_t);
        };
        if (!scalar(inputs.front(), "input") || !scalar(outputs.front(), "output"))
            return EScalarProfile::Unsupported;
        const auto* declarations = view.Declarations();
        if (!declarations || declarations->Coverage().Effects != EDeclarationCoverage::Complete ||
            declarations->Coverage().Authority != EDeclarationCoverage::Complete)
            return EScalarProfile::Unsupported;
        std::size_t effects = 0;
        std::size_t requirements = 0;
        for (const auto& property : declarations->Properties())
        {
            effects += property.Kind() == EContractPropertyKind::Effect ? 1U : 0U;
            requirements +=
                property.Kind() == EContractPropertyKind::AuthorityRequirement ? 1U : 0U;
        }
        if (effects == 0 && requirements == 0)
            return EScalarProfile::Scalar;
        if (effects == 1 && requirements > 0)
            return EScalarProfile::ProtectedScalar;
        return EScalarProfile::Unsupported;
    }
} // namespace ue::contract::detail
