#pragma once

#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <string_view>

namespace ue::benchmarks
{
    struct SPercentage
    {
        int Number = 0;
    };

    [[nodiscard]] TResult<information::SemanticTypeId> ParseSemanticIdentity(std::string_view text);

    [[nodiscard]] bool EqualSemanticIdentities(const information::SemanticTypeId& first,
                                               const information::SemanticTypeId& second) noexcept;

    [[nodiscard]] TResult<void> ValidatePercentage(const SPercentage& value);

    [[nodiscard]] TResult<information::NativeRepresentation>
    CreatePercentageAssociation(const information::RepresentationDescriptor& descriptor);

    [[nodiscard]] bool MatchRepresentation(const information::NativeRepresentation& association,
                                           information::ValueView value) noexcept;

    [[nodiscard]] TResult<information::SemanticValueView>
    BindSemanticView(const information::NativeRepresentation& association,
                     information::ValueView value) noexcept;

    [[nodiscard]] TResult<void>
    ValidateNativeRepresentation(const information::NativeRepresentation& association,
                                 information::ValueView value);

    [[nodiscard]] TResult<void> ValidateSemanticView(information::SemanticValueView value);

    [[nodiscard]] information::Value MakeNativePercentage(int number);

    [[nodiscard]] TResult<information::SemanticValue>
    MakeSemanticPercentage(const information::NativeRepresentation& association, int number);
} // namespace ue::benchmarks
