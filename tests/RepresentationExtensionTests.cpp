#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <cmath>
#include <cstdlib>
#include <expected>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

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
    using ue::information::Value;
    using ue::information::ValueView;

    struct SPercentage
    {
        double Number = 0.0;
    };

    struct SPerMille
    {
        int Number = 0;
    };

    struct SValidationProbe
    {
        int Number = 0;
        mutable int ValidationCalls = 0;
    };

    TResult<void> ValidatePercentage(const SPercentage& value)
    {
        if (!std::isfinite(value.Number) || value.Number < 0.0 || value.Number > 100.0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> ValidatePerMille(const SPerMille& value)
    {
        if (value.Number < 0 || value.Number > 1000)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> ValidateThrowing(const SPercentage& value)
    {
        if (value.Number < 0.0)
        {
            throw std::runtime_error("Custom validation failure");
        }

        return {};
    }

    TResult<void> ValidateProbe(const SValidationProbe& value)
    {
        ++value.ValidationCalls;

        if (value.Number < 0 || value.Number > 100)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool HasError(const TResult<void>& result, std::errc expected)
    {
        return !result && result.error() == std::make_error_code(expected);
    }

    RepresentationDescriptor MakeDescriptor(std::string_view name)
    {
        const auto semanticType = SemanticTypeDescriptor::Create(
                                      SemanticTypeId::Parse("example.ratio").value(), {1, 0, 0})
                                      .value();

        return RepresentationDescriptor::Create(RepresentationId::Parse(name).value(), {1, 0, 0},
                                                semanticType)
            .value();
    }

    NativeRepresentation MakePercentageAssociation()
    {
        return NativeRepresentation::CreateValidated<SPercentage, ValidatePercentage>(
                   MakeDescriptor("example.percentage"))
            .value();
    }

    bool TestCustomRepresentations()
    {
        const auto percentage = MakePercentageAssociation();

        const auto perMille = NativeRepresentation::CreateValidated<SPerMille, ValidatePerMille>(
                                  MakeDescriptor("example.per_mille"))
                                  .value();

        const SPercentage firstValue{25.0};
        const SPerMille secondValue{250};

        const auto first = SemanticValueView::Bind(percentage, ValueView::Borrow(firstValue));

        const auto second = SemanticValueView::Bind(perMille, ValueView::Borrow(secondValue));

        if (!Check(first && second, "Custom semantic bindings succeed"))
        {
            return false;
        }

        return Check(percentage.CanValidate() && perMille.CanValidate(),
                     "Custom validation operations are available") &&
               Check(first->Association()->Descriptor().SemanticId() ==
                         second->Association()->Descriptor().SemanticId(),
                     "Representations share a semantic identity") &&
               Check(first->Association()->Descriptor().Id() !=
                         second->Association()->Descriptor().Id(),
                     "Representations retain distinct identities") &&
               Check(first->Validate().has_value(), "Percentage validation succeeds") &&
               Check(second->Validate().has_value(), "Per mille validation succeeds");
    }

    bool TestContentValidation()
    {
        const auto association = MakePercentageAssociation();

        constexpr double ValidValues[]{0.0, 25.0, 100.0};

        for (const double number : ValidValues)
        {
            const SPercentage value{number};

            if (!Check(association.Validate(ValueView::Borrow(value)).has_value(),
                       "Valid percentage is accepted"))
            {
                return false;
            }
        }

        const double InvalidValues[]{-1.0, 101.0, std::numeric_limits<double>::infinity(),
                                     -std::numeric_limits<double>::infinity(),
                                     std::numeric_limits<double>::quiet_NaN()};

        for (const double number : InvalidValues)
        {
            const SPercentage value{number};

            const auto result = association.Validate(ValueView::Borrow(value));

            if (!Check(HasError(result, std::errc::result_out_of_range),
                       "Invalid percentage is rejected"))
            {
                return false;
            }
        }

        const auto perMille = NativeRepresentation::CreateValidated<SPerMille, ValidatePerMille>(
                                  MakeDescriptor("example.per_mille"))
                                  .value();

        const SPerMille lower{0};
        const SPerMille upper{1000};
        const SPerMille invalidLower{-1};
        const SPerMille invalidUpper{1001};

        return Check(perMille.Validate(ValueView::Borrow(lower)).has_value(),
                     "Lower per mille boundary is accepted") &&
               Check(perMille.Validate(ValueView::Borrow(upper)).has_value(),
                     "Upper per mille boundary is accepted") &&
               Check(HasError(perMille.Validate(ValueView::Borrow(invalidLower)),
                              std::errc::result_out_of_range),
                     "Lower per mille violation is rejected") &&
               Check(HasError(perMille.Validate(ValueView::Borrow(invalidUpper)),
                              std::errc::result_out_of_range),
                     "Upper per mille violation is rejected");
    }

    bool TestValidationBoundary()
    {
        const auto association = MakePercentageAssociation();

        const double unrelated = 25.0;
        const SPerMille incompatible{250};

        const auto first = association.Validate(ValueView::Borrow(unrelated));

        const auto second = association.Validate(ValueView::Borrow(incompatible));

        const auto empty = association.Validate(ValueView{});

        return Check(HasError(first, std::errc::invalid_argument),
                     "Unrelated native scalar is rejected") &&
               Check(HasError(second, std::errc::invalid_argument),
                     "Different native representation is rejected") &&
               Check(HasError(empty, std::errc::invalid_argument),
                     "Empty native information is rejected");
    }

    bool TestOptionalValidation()
    {
        const auto association =
            NativeRepresentation::Create<SPercentage>(MakeDescriptor("example.percentage")).value();

        const SPercentage number{25.0};

        const auto bound = SemanticValueView::Bind(association, ValueView::Borrow(number));

        if (!Check(bound.has_value(), "Binding does not require validation support"))
        {
            return false;
        }

        return Check(!association.CanValidate(), "Validation is not enabled") &&
               Check(HasError(bound->Validate(), std::errc::operation_not_supported),
                     "Unavailable validation is reported explicitly") &&
               Check(HasError(association.Validate(ValueView{}), std::errc::invalid_argument),
                     "Empty native information remains invalid");
    }

    bool TestMutationAndCloning()
    {
        const auto association = MakePercentageAssociation();

        auto owner =
            SemanticValue::Bind(association, Value::MakeCopyable<SPercentage>(SPercentage{25.0}))
                .value();

        if (!Check(owner.Validate().has_value(), "Initial owned information is valid"))
        {
            return false;
        }

        auto* native = owner.AsNativeMutable().TryGet<SPercentage>();

        if (!Check(native != nullptr, "Mutable custom object is accessible"))
        {
            return false;
        }

        native->Number = 125.0;

        if (!Check(owner.HasValue(), "Invalid content remains representable") ||
            !Check(HasError(owner.Validate(), std::errc::result_out_of_range),
                   "Mutation requires renewed validation"))
        {
            return false;
        }

        auto cloned = owner.Clone();

        if (!Check(cloned.has_value(), "Cloning does not implicitly validate content") ||
            !Check(HasError(cloned->Validate(), std::errc::result_out_of_range),
                   "Clone preserves invalid content"))
        {
            return false;
        }

        native->Number = 50.0;

        return Check(owner.Validate().has_value(), "Corrected content passes renewed validation") &&
               Check(HasError(cloned->Validate(), std::errc::result_out_of_range),
                     "Cloned content remains independent") &&
               Check(cloned->Association() == owner.Association(),
                     "Clone preserves the validation association");
    }

    bool TestValidationLifetime()
    {
        auto association = MakePercentageAssociation();

        auto copied = association;
        const auto transferred = std::move(copied);

        const SPercentage number{25.0};
        const auto view = ValueView::Borrow(number);

        const SemanticValueView emptyView;
        const SemanticValue emptyOwner;

        const auto emptyViewResult = emptyView.Validate();
        const auto emptyOwnerResult = emptyOwner.Validate();

        const auto expectedError = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(!copied.CanValidate(), "Moved association exposes no validation operation") &&
               Check(HasError(copied.Validate(view), std::errc::invalid_argument),
                     "Moved association rejects validation") &&
               Check(transferred.CanValidate(),
                     "Transferred association preserves validation support") &&
               Check(transferred.Validate(view).has_value(),
                     "Transferred validation operation remains usable") &&
               Check(!emptyViewResult && emptyViewResult.error() == expectedError,
                     "Empty semantic view reports invalid state") &&
               Check(!emptyOwnerResult && emptyOwnerResult.error() == expectedError,
                     "Empty semantic owner reports invalid state");
    }

    bool TestValidationException()
    {
        const auto association =
            NativeRepresentation::CreateValidated<SPercentage, ValidateThrowing>(
                MakeDescriptor("example.percentage"))
                .value();

        const SPercentage number{-1.0};

        const auto bound = SemanticValueView::Bind(association, ValueView::Borrow(number));

        if (!Check(bound.has_value(), "Binding does not execute the validator"))
        {
            return false;
        }

        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto result = bound->Validate();
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        return Check(exceptionCaught, "Native validation exception propagates") &&
               Check(bound->HasValue(), "Validation failure preserves the binding");
    }

    bool TestExplicitValidationDispatch()
    {
        const auto association =
            NativeRepresentation::CreateValidated<SValidationProbe, ValidateProbe>(
                MakeDescriptor("example.validation_probe"))
                .value();

        const SValidationProbe number{25, 0};

        const auto view = ValueView::Borrow(number);

        const auto bound = SemanticValueView::Bind(association, view);

        if (!Check(bound.has_value(), "Probe binding succeeds") ||
            !Check(association.CanValidate(), "Probe validation is available") ||
            !Check(association.Matches(view), "Probe native matching succeeds") ||
            !Check(number.ValidationCalls == 0, "Binding and matching do not invoke validation"))
        {
            return false;
        }

        const int incompatible = 25;

        if (!Check(HasError(association.Validate(ValueView::Borrow(incompatible)),
                            std::errc::invalid_argument),
                   "Incompatible input is rejected before validation") ||
            !Check(number.ValidationCalls == 0, "No probe validation has been invoked"))
        {
            return false;
        }

        if (!Check(bound->Validate().has_value(), "Explicit semantic validation succeeds") ||
            !Check(number.ValidationCalls == 1, "Explicit validation invokes the callback once") ||
            !Check(bound->Validate().has_value(), "Repeated semantic validation succeeds") ||
            !Check(number.ValidationCalls == 2, "Validation results are not cached"))
        {
            return false;
        }

        auto owner =
            SemanticValue::Bind(association,
                                Value::MakeCopyable<SValidationProbe>(SValidationProbe{125, 0}))
                .value();

        const auto* original = owner.AsReadOnly().NativeView().TryGet<SValidationProbe>();

        if (!Check(original != nullptr, "Owned validation probe is accessible") ||
            !Check(original->ValidationCalls == 0, "Owned binding does not invoke validation"))
        {
            return false;
        }

        auto cloned = owner.Clone();

        if (!Check(cloned.has_value(), "Probe cloning succeeds"))
        {
            return false;
        }

        const auto* copy = cloned->AsReadOnly().NativeView().TryGet<SValidationProbe>();

        if (!Check(copy != nullptr && copy != original, "Clone owns a distinct validation probe") ||
            !Check(original->ValidationCalls == 0 && copy->ValidationCalls == 0,
                   "Cloning does not invoke validation"))
        {
            return false;
        }

        return Check(HasError(cloned->Validate(), std::errc::result_out_of_range),
                     "Explicit validation rejects invalid cloned content") &&
               Check(copy->ValidationCalls == 1,
                     "Invalid content invokes validation exactly once") &&
               Check(original->ValidationCalls == 0,
                     "Original probe remains independently unvalidated");
    }
} // namespace

int main()
{
    const bool customPassed = TestCustomRepresentations();
    const bool contentPassed = TestContentValidation();
    const bool boundaryPassed = TestValidationBoundary();
    const bool optionalPassed = TestOptionalValidation();
    const bool mutationPassed = TestMutationAndCloning();
    const bool lifetimePassed = TestValidationLifetime();
    const bool exceptionPassed = TestValidationException();
    const bool dispatchPassed = TestExplicitValidationDispatch();

    std::cout << "NativeRepresentation: size=" << sizeof(NativeRepresentation)
              << ", alignment=" << alignof(NativeRepresentation) << " bytes\n";

    std::cout << "SemanticValueView: size=" << sizeof(SemanticValueView)
              << ", alignment=" << alignof(SemanticValueView) << " bytes\n";

    std::cout << "SemanticValue: size=" << sizeof(SemanticValue)
              << ", alignment=" << alignof(SemanticValue) << " bytes\n";

    if (!customPassed || !contentPassed || !boundaryPassed || !optionalPassed || !mutationPassed ||
        !lifetimePassed || !exceptionPassed || !dispatchPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All representation extension tests passed.\n";

    return EXIT_SUCCESS;
}
