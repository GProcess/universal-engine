#include "RepresentationBenchmarkOperations.hpp"

#include <expected>
#include <system_error>

namespace ue::benchmarks
{
    TResult<information::SemanticTypeId> ParseSemanticIdentity(std::string_view text)
    {
        return information::SemanticTypeId::Parse(text);
    }

    bool EqualSemanticIdentities(const information::SemanticTypeId& first,
                                 const information::SemanticTypeId& second) noexcept
    {
        return first == second;
    }

    TResult<void> ValidatePercentage(const SPercentage& value)
    {
        if (value.Number < 0 || value.Number > 100)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<information::NativeRepresentation>
    CreatePercentageAssociation(const information::RepresentationDescriptor& descriptor)
    {
        return information::NativeRepresentation::CreateValidated<SPercentage, ValidatePercentage>(
            descriptor);
    }

    bool MatchRepresentation(const information::NativeRepresentation& association,
                             information::ValueView value) noexcept
    {
        return association.Matches(value);
    }

    TResult<information::SemanticValueView>
    BindSemanticView(const information::NativeRepresentation& association,
                     information::ValueView value) noexcept
    {
        return information::SemanticValueView::Bind(association, value);
    }

    TResult<void> ValidateNativeRepresentation(const information::NativeRepresentation& association,
                                               information::ValueView value)
    {
        return association.Validate(value);
    }

    TResult<void> ValidateSemanticView(information::SemanticValueView value)
    {
        return value.Validate();
    }

    information::Value MakeNativePercentage(int number)
    {
        return information::Value::Make<SPercentage>(SPercentage{number});
    }

    TResult<information::SemanticValue>
    MakeSemanticPercentage(const information::NativeRepresentation& association, int number)
    {
        return information::SemanticValue::Bind(
            association, information::Value::Make<SPercentage>(SPercentage{number}));
    }
} // namespace ue::benchmarks
