#include <ue/foundation/Result.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <cstdlib>
#include <expected>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace
{
    using ue::TResult;

    using ue::information::ConversionDescriptor;
    using ue::information::ConversionId;
    using ue::information::EConversionPreservation;
    using ue::information::EConversionReversibility;
    using ue::information::NativeConversion;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SConversionGuarantees;
    using ue::information::SConversionPolicy;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValueView;
    using ue::information::Value;
    using ue::information::ValueView;

    struct SInput
    {
        int Number = 0;
        mutable int ValidationCalls = 0;
        mutable int AssessmentCalls = 0;
        mutable int ConversionCalls = 0;
    };

    struct SOutput
    {
        int Number = 0;
    };

    static_assert(std::is_trivially_copyable_v<SConversionPolicy>);

    static_assert(!SConversionPolicy{}.AllowLossy);
    static_assert(!SConversionPolicy{}.RequireReversible);
    static_assert(!SConversionPolicy{}.RequireSourceValidation);
    static_assert(!SConversionPolicy{}.RequireTargetValidation);

    constexpr SConversionGuarantees ConditionalGuarantees{EConversionPreservation::Conditional,
                                                          EConversionReversibility::Conditional};

    TResult<void> ValidateInput(const SInput& input)
    {
        ++input.ValidationCalls;

        if (input.Number < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> ValidateOutput(const SOutput& output)
    {
        if (output.Number < 0 || output.Number > 10)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<Value> ConvertTruncated(const SInput& input)
    {
        ++input.ConversionCalls;

        return Value::MakeCopyable<SOutput>(SOutput{input.Number / 1000});
    }

    TResult<SConversionGuarantees> AssessInput(const SInput& input)
    {
        ++input.AssessmentCalls;

        if (input.Number % 1000 == 0)
        {
            return SConversionGuarantees{EConversionPreservation::Lossless,
                                         EConversionReversibility::Reversible};
        }

        return SConversionGuarantees{EConversionPreservation::Lossy,
                                     EConversionReversibility::Irreversible};
    }

    TResult<SConversionGuarantees> AssessFailure(const SInput& input)
    {
        ++input.AssessmentCalls;

        return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
    }

    TResult<SConversionGuarantees> AssessUnresolved(const SInput& input)
    {
        ++input.AssessmentCalls;

        return SConversionGuarantees{};
    }

    TResult<SConversionGuarantees> AssessInvalid(const SInput& input)
    {
        ++input.AssessmentCalls;

        return SConversionGuarantees{static_cast<EConversionPreservation>(-1),
                                     EConversionReversibility::Undetermined};
    }

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ResultType> bool HasError(const TResult<ResultType>& result, std::errc error)
    {
        return !result && result.error() == std::make_error_code(error);
    }

    RepresentationDescriptor MakeDescriptor(std::string_view representation)
    {
        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("example.duration").value(), {1, 0, 0})
                                  .value();

        return RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                                {1, 0, 0}, semantic)
            .value();
    }

    struct SEndpoints
    {
        NativeRepresentation Source;
        NativeRepresentation Target;
    };

    SEndpoints MakeEndpoints(bool validateSource = true, bool validateTarget = true)
    {
        return {
            validateSource
                ? NativeRepresentation::CreateValidated<SInput, ValidateInput>(
                      MakeDescriptor("example.milliseconds"))
                      .value()
                : NativeRepresentation::Create<SInput>(MakeDescriptor("example.milliseconds"))
                      .value(),

            validateTarget
                ? NativeRepresentation::CreateValidated<SOutput, ValidateOutput>(
                      MakeDescriptor("example.seconds"))
                      .value()
                : NativeRepresentation::Create<SOutput>(MakeDescriptor("example.seconds")).value()};
    }

    ConversionDescriptor MakeDefinition(const SEndpoints& endpoints,
                                        SConversionGuarantees guarantees = ConditionalGuarantees)
    {
        return ConversionDescriptor::Create(
                   ConversionId::Parse("example.duration_conversion").value(), {1, 0, 0},
                   endpoints.Source, endpoints.Target, guarantees)
            .value();
    }

    template <TResult<SConversionGuarantees> (&Assessor)(const SInput&) = AssessInput>
    NativeConversion MakeAssessed(const SEndpoints& endpoints,
                                  SConversionGuarantees guarantees = ConditionalGuarantees)
    {
        return NativeConversion::CreateAssessed<SInput, SOutput, ConvertTruncated, Assessor>(
                   MakeDefinition(endpoints, guarantees))
            .value();
    }

    NativeConversion MakeDeclared(const SEndpoints& endpoints, SConversionGuarantees guarantees)
    {
        return NativeConversion::Create<SInput, SOutput, ConvertTruncated>(
                   MakeDefinition(endpoints, guarantees))
            .value();
    }

    SemanticValueView BindInput(const SEndpoints& endpoints, const SInput& input)
    {
        return SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(input)).value();
    }

    bool TestConditionalPreservation()
    {
        const auto endpoints = MakeEndpoints();

        const auto converter = MakeAssessed(endpoints);

        const SInput exact{5000};
        const SInput fractional{1750};

        const auto first = converter.Convert(BindInput(endpoints, exact));

        const auto second = converter.Convert(BindInput(endpoints, fractional));

        if (!Check(converter.CanAssess(), "Conditional assessment is available") ||
            !Check(first.has_value(), "Exact conditional conversion succeeds") ||
            !Check(HasError(second, std::errc::operation_not_supported),
                   "Conditional loss is rejected by default") ||
            !Check(fractional.AssessmentCalls == 1 && fractional.ConversionCalls == 0,
                   "Assessment rejects loss before conversion"))
        {
            return false;
        }

        const auto third = converter.Convert(BindInput(endpoints, fractional),
                                             SConversionPolicy{.AllowLossy = true});

        if (!Check(third.has_value(), "Explicitly accepted conditional loss succeeds"))
        {
            return false;
        }

        const auto* output = third->AsReadOnly().NativeView().TryGet<SOutput>();

        return Check(output != nullptr && output->Number == 1,
                     "Accepted conversion produces truncated output") &&
               Check(exact.AssessmentCalls == 1 && exact.ConversionCalls == 1,
                     "Exact conversion evaluates and executes once") &&
               Check(fractional.AssessmentCalls == 2 && fractional.ConversionCalls == 1,
                     "Only accepted fractional conversion executes");
    }

    bool TestDeclaredPreservation()
    {
        const auto endpoints = MakeEndpoints();

        const auto lossy = MakeDeclared(
            endpoints, {EConversionPreservation::Lossy, EConversionReversibility::Irreversible});

        const auto unknown = MakeDeclared(endpoints, SConversionGuarantees{});

        const SInput input{1750};

        const auto source = BindInput(endpoints, input);

        const auto first = lossy.Convert(source);

        const auto second = unknown.Convert(source, SConversionPolicy{.AllowLossy = true});

        if (!Check(HasError(first, std::errc::operation_not_supported),
                   "Declared loss requires explicit acceptance") ||
            !Check(HasError(second, std::errc::operation_not_supported),
                   "Accepting loss does not accept unknown guarantees") ||
            !Check(input.ValidationCalls == 0 && input.ConversionCalls == 0,
                   "Impossible policies reject before provider execution"))
        {
            return false;
        }

        const auto third = lossy.Convert(source, SConversionPolicy{.AllowLossy = true});

        return Check(third.has_value(), "Explicitly accepted declared loss succeeds") &&
               Check(input.AssessmentCalls == 0 && input.ConversionCalls == 1,
                     "Unconditional conversion needs no assessment");
    }

    bool TestRequiredReversibility()
    {
        const auto endpoints = MakeEndpoints();

        const auto converter = MakeAssessed(endpoints);

        const SInput exact{5000};
        const SInput fractional{1750};

        const SConversionPolicy policy{.AllowLossy = true, .RequireReversible = true};

        const auto first = converter.Convert(BindInput(endpoints, exact), policy);

        const auto second = converter.Convert(BindInput(endpoints, fractional), policy);

        return Check(first.has_value(), "Reversible conditional conversion succeeds") &&
               Check(HasError(second, std::errc::operation_not_supported),
                     "Reversibility requirement independently rejects") &&
               Check(fractional.AssessmentCalls == 1 && fractional.ConversionCalls == 0,
                     "Irreversible result is rejected before conversion");
    }

    bool TestIndependentAssessment()
    {
        const auto endpoints = MakeEndpoints();

        const auto converter = MakeAssessed(
            endpoints, {EConversionPreservation::Lossy, EConversionReversibility::Conditional});

        const SInput input{5000};

        const auto source = BindInput(endpoints, input);

        const auto first = converter.Convert(source, SConversionPolicy{.AllowLossy = true});

        if (!Check(first.has_value(), "Declared preservation satisfies the policy") ||
            !Check(input.AssessmentCalls == 0,
                   "Unrequired conditional reversibility is not evaluated"))
        {
            return false;
        }

        const auto second = converter.Convert(
            source, SConversionPolicy{.AllowLossy = true, .RequireReversible = true});

        return Check(second.has_value(), "Conditional reversibility can be established") &&
               Check(input.AssessmentCalls == 1, "Required reversibility invokes assessment");
    }

    bool TestMissingAssessment()
    {
        const auto endpoints = MakeEndpoints();

        const auto unassessed = MakeDeclared(endpoints, ConditionalGuarantees);

        const auto unnecessary =
            NativeConversion::CreateAssessed<SInput, SOutput, ConvertTruncated, AssessInput>(
                MakeDefinition(endpoints, {EConversionPreservation::Lossy,
                                           EConversionReversibility::Irreversible}));

        const SInput input{5000};

        const auto result = unassessed.Convert(BindInput(endpoints, input));

        return Check(!unassessed.CanAssess(), "Absent assessment is explicitly represented") &&
               Check(HasError(result, std::errc::operation_not_supported),
                     "Required unavailable assessment is rejected") &&
               Check(HasError(unnecessary, std::errc::invalid_argument),
                     "Assessment requires a conditional declaration") &&
               Check(input.ValidationCalls == 0 && input.ConversionCalls == 0,
                     "Unavailable assessment prevents provider execution");
    }

    bool TestAssessmentOutcomes()
    {
        const auto endpoints = MakeEndpoints();

        const auto failure = MakeAssessed<AssessFailure>(endpoints);

        const auto unresolved = MakeAssessed<AssessUnresolved>(endpoints);

        const auto invalid = MakeAssessed<AssessInvalid>(endpoints);

        const SInput input{5000};

        const auto source = BindInput(endpoints, input);

        const auto first = failure.Convert(source);

        const auto second = unresolved.Convert(source, SConversionPolicy{.AllowLossy = true});

        const auto third = invalid.Convert(source);

        return Check(HasError(first, std::errc::result_out_of_range),
                     "Assessment error is preserved") &&
               Check(HasError(second, std::errc::operation_not_supported),
                     "Unresolved guarantees are rejected") &&
               Check(HasError(third, std::errc::invalid_argument),
                     "Invalid assessment metadata is rejected") &&
               Check(input.AssessmentCalls == 3 && input.ConversionCalls == 0,
                     "Failed assessments never invoke conversion");
    }

    bool TestValidationRequirements()
    {
        const auto noSource = MakeEndpoints(false, true);
        const auto noTarget = MakeEndpoints(true, false);
        const auto complete = MakeEndpoints();

        const auto firstConverter = MakeAssessed(noSource);
        const auto secondConverter = MakeAssessed(noTarget);
        const auto thirdConverter = MakeAssessed(complete);

        const SInput input{5000};

        const SConversionPolicy policy{.RequireSourceValidation = true,
                                       .RequireTargetValidation = true};

        const auto first = firstConverter.Convert(BindInput(noSource, input), policy);

        const auto second = secondConverter.Convert(BindInput(noTarget, input), policy);

        if (!Check(HasError(first, std::errc::operation_not_supported),
                   "Missing mandatory source validator is rejected") ||
            !Check(HasError(second, std::errc::operation_not_supported),
                   "Missing mandatory target validator is rejected") ||
            !Check(input.ValidationCalls == 0 && input.AssessmentCalls == 0 &&
                       input.ConversionCalls == 0,
                   "Missing validators reject before provider execution"))
        {
            return false;
        }

        const auto third = thirdConverter.Convert(BindInput(complete, input), policy);

        const auto fourth = firstConverter.Convert(BindInput(noSource, input));

        const auto fifth = secondConverter.Convert(BindInput(noTarget, input));

        return Check(third.has_value(), "Available mandatory validators satisfy policy") &&
               Check(fourth.has_value() && fifth.has_value(),
                     "Unavailable optional validators do not prevent conversion");
    }

    bool TestValidationOrder()
    {
        const auto endpoints = MakeEndpoints();

        const auto converter = MakeAssessed(endpoints);

        const SInput invalidSource{-1000};
        const SInput invalidTarget{11000};

        const auto first = converter.Convert(BindInput(endpoints, invalidSource));

        const auto second = converter.Convert(BindInput(endpoints, invalidTarget));

        return Check(HasError(first, std::errc::result_out_of_range),
                     "Source validation error is preserved") &&
               Check(invalidSource.ValidationCalls == 1 && invalidSource.AssessmentCalls == 0 &&
                         invalidSource.ConversionCalls == 0,
                     "Invalid source rejects before assessment") &&
               Check(HasError(second, std::errc::result_out_of_range),
                     "Invalid target content is rejected") &&
               Check(invalidTarget.ValidationCalls == 1 && invalidTarget.AssessmentCalls == 1 &&
                         invalidTarget.ConversionCalls == 1,
                     "Target validation occurs after conversion");
    }
} // namespace

int main()
{
    const bool conditionalPassed = TestConditionalPreservation();

    const bool declaredPassed = TestDeclaredPreservation();

    const bool reversiblePassed = TestRequiredReversibility();

    const bool independentPassed = TestIndependentAssessment();

    const bool unavailablePassed = TestMissingAssessment();

    const bool outcomesPassed = TestAssessmentOutcomes();

    const bool requirementsPassed = TestValidationRequirements();

    const bool orderPassed = TestValidationOrder();

    std::cout << "SConversionPolicy: size=" << sizeof(SConversionPolicy)
              << ", alignment=" << alignof(SConversionPolicy) << " bytes\n";

    std::cout << "NativeConversion: size=" << sizeof(NativeConversion)
              << ", alignment=" << alignof(NativeConversion) << " bytes\n";

    if (!conditionalPassed || !declaredPassed || !reversiblePassed || !independentPassed ||
        !unavailablePassed || !outcomesPassed || !requirementsPassed || !orderPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All conversion policy tests passed.\n";

    return EXIT_SUCCESS;
}
