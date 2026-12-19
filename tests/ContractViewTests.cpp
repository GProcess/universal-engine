#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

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
    using ue::contract::EConditionStage;
    using ue::contract::EContractPropertyKind;
    using ue::contract::EInformationPresence;
    using ue::contract::EPropertyRequirement;
    using ue::contract::InformationRequirement;
    using ue::contract::SConditionContext;
    using ue::contract::SContractFacets;
    using ue::contract::SNamedArgument;
    using ue::contract::SPropertyAssessment;
    using ue::information::ContractId;
    using ue::information::ContractPropertyId;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValueView;
    using ue::information::ValueView;

    template <typename SignatureType>
    concept CTemporarySignatureAccepted =
        requires(SignatureType&& signature) { ContractView::Create(std::move(signature)); };

    static_assert(!std::is_default_constructible_v<ContractView>);
    static_assert(std::is_trivially_copyable_v<ContractView>);
    static_assert(std::is_nothrow_copy_constructible_v<ContractView>);
    static_assert(std::is_nothrow_move_constructible_v<ContractView>);
    static_assert(!CTemporarySignatureAccepted<ContractSignature>);
    static_assert(!std::is_constructible_v<std::reference_wrapper<const ContractConditions>,
                                           ContractConditions&&>);
    static_assert(!std::is_constructible_v<std::reference_wrapper<const ContractDeclarations>,
                                           ContractDeclarations&&>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    bool HasError(const TResult<ValueType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    ContractSignature MakeSignature(std::vector<InformationRequirement> inputs = {},
                                    std::vector<InformationRequirement> outputs = {})
    {
        auto descriptor =
            ContractDescriptor::Create(ContractId::Parse("example.reading").value(), {1, 0, 0})
                .value();

        return ContractSignature::Create(std::move(descriptor), std::move(inputs),
                                         std::move(outputs))
            .value();
    }

    struct SReading
    {
        int Value;
        int* Calls;
    };

    TResult<void> ValidateReading(const SReading& reading)
    {
        ++*reading.Calls;

        if (reading.Value < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    NativeRepresentation MakeRepresentation()
    {
        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("example.reading.value").value(), {1, 0, 0})
                                  .value();

        const auto representation =
            RepresentationDescriptor::Create(
                RepresentationId::Parse("example.reading.native").value(), {1, 0, 0}, semantic)
                .value();

        return NativeRepresentation::CreateValidated<SReading, ValidateReading>(representation)
            .value();
    }

    InformationRequirement MakeRequirement(std::string_view name,
                                           const NativeRepresentation& representation)
    {
        return InformationRequirement::Create(name, representation, EInformationPresence::Required)
            .value();
    }

    SNamedArgument Bind(std::string_view name, const NativeRepresentation& representation,
                        const SReading& reading)
    {
        return {name, SemanticValueView::Bind(representation, ValueView::Borrow(reading)).value()};
    }

    TResult<void> UnexpectedCondition(const SConditionContext&)
    {
        throw std::runtime_error("Inspection executed a condition");
    }

    TResult<SPropertyAssessment> UnexpectedAssessment(const ContractDescriptor&,
                                                      const ContractProperty&)
    {
        throw std::runtime_error("Unexpected assessment");
    }

    TResult<void> CheckEven(const SConditionContext& context)
    {
        const auto* argument = context.FindInput("reading");
        const auto* reading =
            argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<SReading>();

        if (reading == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (reading->Value % 2 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> CheckResult(const SConditionContext& context)
    {
        const auto* input = context.FindInput("reading");
        const auto* output = context.FindOutput("result");
        const auto* reading =
            input == nullptr ? nullptr : input->Value.NativeView().TryGet<SReading>();
        const auto* result =
            output == nullptr ? nullptr : output->Value.NativeView().TryGet<SReading>();

        if (reading == nullptr || result == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (result->Value != reading->Value)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    ContractProperty MakeProperty(EPropertyRequirement requirement)
    {
        return ContractProperty::Create(ContractPropertyId::Parse("example.reading.even").value(),
                                        EContractPropertyKind::Guarantee, requirement)
            .value();
    }

    TResult<SPropertyAssessment> AssessReading(const ContractDescriptor& descriptor,
                                               const ContractProperty& property)
    {
        if (descriptor.Id().Text() == "example.reading" && descriptor.Version().Major == 1 &&
            property.Kind() == EContractPropertyKind::Guarantee &&
            property.Id().Text() == "example.reading.even")
        {
            return SPropertyAssessment{.Supported = true};
        }

        return SPropertyAssessment{};
    }

    bool TestComposition()
    {
        const auto signature = MakeSignature();
        const auto condition = ContractCondition::Create("never_called", EConditionPhase::Invariant,
                                                         UnexpectedCondition)
                                   .value();
        const auto conditions = ContractConditions::Create(signature, {condition}).value();
        const auto declarations =
            ContractDeclarations::Create(signature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireSupport)})
                .value();

        const auto view = ContractView::Create(signature, {.Conditions = std::cref(conditions),
                                                           .Declarations = std::cref(declarations)})
                              .value();

        auto copied = view;
        const auto moved = std::move(copied);

        return Check(view.CheckAssociations().has_value() && &moved.Signature() == &signature &&
                         moved.Conditions() == &conditions &&
                         moved.Declarations() == &declarations &&
                         copied.CheckAssociations().has_value(),
                     "Composition borrows exact facets without executing or copying definitions");
    }

    bool TestMismatchedFacets()
    {
        const auto signature = MakeSignature();
        const auto independent = signature;
        const auto descriptorCopy = signature.Descriptor();
        const auto conditions = ContractConditions::Create(independent, {}).value();
        const auto declarations = ContractDeclarations::Create(descriptorCopy, {}).value();
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(
            HasError(ContractView::Create(signature, {.Conditions = std::cref(conditions)}),
                     invalid) &&
                HasError(ContractView::Create(signature, {.Declarations = std::cref(declarations)}),
                         invalid),
            "Independent objects with equal identity and version are not substituted");
    }

    bool TestInvalidState()
    {
        auto signature = MakeSignature();
        auto conditions = ContractConditions::Create(signature, {}).value();
        auto declarations = ContractDeclarations::Create(signature.Descriptor(), {}).value();

        const auto withConditions =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();

        const auto withDeclarations =
            ContractView::Create(signature, {.Declarations = std::cref(declarations)}).value();

        const auto bare = ContractView::Create(signature).value();
        const auto movedConditions = std::move(conditions);
        const auto movedDeclarations = std::move(declarations);
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        if (!Check(movedConditions.HasValue() && movedDeclarations.HasValue() &&
                       HasError(withConditions.ValidateBefore({}), invalid) &&
                       HasError(withDeclarations.CheckMandatoryProperties(), invalid),
                   "Moved-from optional facets are rejected"))
        {
            return false;
        }

        const auto movedSignature = std::move(signature);

        return Check(movedSignature.HasValue() && HasError(bare.CheckAssociations(), invalid) &&
                         HasError(bare.ValidateAfter({}, {}), invalid) &&
                         HasError(ContractView::Create(signature),
                                  std::make_error_code(std::errc::invalid_argument)),
                     "Moved-from signature invalidates composition");
    }

    bool TestOptionalFacets()
    {
        const auto representation = MakeRepresentation();
        const auto signature = MakeSignature({MakeRequirement("reading", representation)},
                                             {MakeRequirement("result", representation)});
        const auto view = ContractView::Create(signature).value();

        int calls = 0;
        SReading reading{2, &calls};
        SReading result{2, &calls};
        const std::array inputs{Bind("reading", representation, reading)};
        const std::array outputs{Bind("result", representation, result)};

        if (!Check(view.Conditions() == nullptr && view.Declarations() == nullptr &&
                       view.CheckMandatoryProperties(UnexpectedAssessment).has_value() &&
                       HasError(view.ValidateAfter(inputs, {}),
                                std::make_error_code(std::errc::invalid_argument)) &&
                       calls == 0,
                   "Absent facets are explicit; both structures precede callbacks"))
        {
            return false;
        }

        if (!Check(view.ValidateBefore(inputs).has_value() && calls == 1 &&
                       view.ValidateAfter(inputs, outputs).has_value() && calls == 3,
                   "Bare signature retains input and output content validation"))
        {
            return false;
        }

        result.Value = -1;

        return Check(HasError(view.ValidateAfter(inputs, outputs),
                              std::make_error_code(std::errc::result_out_of_range)) &&
                         calls == 5,
                     "Bare composition preserves output validation errors");
    }

    bool TestMandatoryProperties()
    {
        const auto signature = MakeSignature();
        const auto supported =
            ContractDeclarations::Create(signature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireSupport)})
                .value();
        const auto enforced =
            ContractDeclarations::Create(signature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireEnforcement)})
                .value();

        const auto supportedView =
            ContractView::Create(signature, {.Declarations = std::cref(supported)}).value();
        const auto enforcedView =
            ContractView::Create(signature, {.Declarations = std::cref(enforced)}).value();
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(
                   HasError(supportedView.CheckMandatoryProperties(), unsupported) &&
                       supportedView.CheckMandatoryProperties(AssessReading).has_value() &&
                       HasError(enforcedView.CheckMandatoryProperties(AssessReading), unsupported),
                   "Composition preserves mandatory assessment and fail-closed refusal") &&
               Check(enforcedView.ValidateBefore({}).has_value(),
                     "Argument validation remains separate from property assessment");
    }

    // Consumer-defined extension: not registered with or known by the engine.
    struct SReadingContract
    {
        ContractView View;
        int Maximum;

        TResult<void> ValidateBefore(ArgumentSequenceView inputs) const
        {
            const auto validated = View.ValidateBefore(inputs, {.RequireContentValidation = true});

            if (!validated)
            {
                return validated;
            }

            const SConditionContext context{inputs, {}, EConditionStage::Before};
            const auto* argument = context.FindInput("reading");
            const auto* reading =
                argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<SReading>();

            if (reading == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            if (reading->Value > Maximum)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return {};
        }
    };

    bool TestCustomExtension()
    {
        const auto representation = MakeRepresentation();
        const auto signature = MakeSignature({MakeRequirement("reading", representation)},
                                             {MakeRequirement("result", representation)});
        const auto conditions =
            ContractConditions::Create(
                signature,
                {ContractCondition::Create("even", EConditionPhase::Precondition, CheckEven)
                     .value(),
                 ContractCondition::Create("exact", EConditionPhase::Postcondition, CheckResult)
                     .value()})
                .value();
        const auto declarations =
            ContractDeclarations::Create(signature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireSupport)})
                .value();
        const auto view = ContractView::Create(signature, {.Conditions = std::cref(conditions),
                                                           .Declarations = std::cref(declarations)})
                              .value();

        const SReadingContract narrow{view, 10};
        const SReadingContract wide{view, 100};

        int calls = 0;
        SReading reading{8, &calls};
        SReading result{8, &calls};
        const std::array inputs{Bind("reading", representation, reading)};
        const std::array outputs{Bind("result", representation, result)};
        const auto range = std::make_error_code(std::errc::result_out_of_range);

        if (!Check(view.CheckMandatoryProperties(AssessReading).has_value() &&
                       narrow.ValidateBefore(inputs).has_value() &&
                       view.ValidateAfter(inputs, outputs).has_value(),
                   "Custom type, representation, conditions and declarations compose"))
        {
            return false;
        }

        result.Value = 9;

        if (!Check(HasError(view.ValidateAfter(inputs, outputs), range),
                   "Relational postcondition rejects incorrect output"))
        {
            return false;
        }

        reading.Value = 9;

        if (!Check(HasError(wide.ValidateBefore(inputs), range),
                   "Contract precondition rejects odd input"))
        {
            return false;
        }

        reading.Value = 12;

        if (!Check(HasError(narrow.ValidateBefore(inputs), range) &&
                       wide.ValidateBefore(inputs).has_value(),
                   "Independent consumer extensions add distinct runtime limits"))
        {
            return false;
        }

        reading.Value = -2;

        return Check(HasError(wide.ValidateBefore(inputs), range),
                     "Custom representation validation still rejects negative input");
    }

    bool TestComposedPreflight()
    {
        const auto validated = MakeRepresentation();
        const auto unvalidated =
            NativeRepresentation::Create<SReading>(validated.Descriptor()).value();
        const auto independent = unvalidated;

        const auto signature = MakeSignature({MakeRequirement("reading", validated)},
                                             {MakeRequirement("result", unvalidated)});
        const auto conditions =
            ContractConditions::Create(
                signature, {ContractCondition::Create("never_called", EConditionPhase::Invariant,
                                                      UnexpectedCondition)
                                .value()})
                .value();

        const auto bare = ContractView::Create(signature).value();
        const auto guarded =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();

        int inputCalls = 0;
        int outputCalls = 0;
        const SReading reading{2, &inputCalls};
        const SReading result{2, &outputCalls};

        const std::array inputs{Bind("reading", validated, reading)};
        const std::array outputs{Bind("result", unvalidated, result)};
        const std::array wrongOutputs{Bind("result", independent, result)};

        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        for (const auto view : {bare, guarded})
        {
            if (!Check(HasError(view.ValidateAfter(inputs, {}), invalid) &&
                           HasError(view.ValidateAfter(inputs, wrongOutputs), invalid) &&
                           HasError(view.ValidateAfter(inputs, outputs,
                                                       {.RequireContentValidation = true}),
                                    unsupported) &&
                           inputCalls == 0 && outputCalls == 0,
                       "Both composition paths reject invalid outputs before any callback"))
            {
                return false;
            }
        }

        return Check(bare.ValidateAfter(inputs, outputs).has_value() && inputCalls == 1 &&
                         outputCalls == 0,
                     "Default policy runs available validators without requiring all");
    }

    bool TestMovedRepresentation()
    {
        const auto validated = MakeRepresentation();
        auto optionalRepresentation = validated;

        const auto optionalOutput =
            InformationRequirement::Create("optional", optionalRepresentation,
                                           EInformationPresence::Optional)
                .value();

        const auto signature =
            MakeSignature({MakeRequirement("reading", validated)}, {optionalOutput});
        const auto view = ContractView::Create(signature).value();

        int calls = 0;
        const SReading reading{2, &calls};
        const std::array inputs{Bind("reading", validated, reading)};

        const auto transferred = std::move(optionalRepresentation);
        const auto invalidState = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(transferred.HasValue() && view.CheckAssociations().has_value() &&
                         HasError(view.ValidateAfter(inputs, {}), invalidState) && calls == 0,
                     "An absent optional output still requires a valid definition") &&
               Check(view.ValidateBefore(inputs).has_value() && calls == 1,
                     "Before validation does not validate the output sequence");
    }

    TResult<void> ThrowingReading(const SReading& reading)
    {
        ++*reading.Calls;

        throw std::runtime_error("Audit validator failure");
    }

    template <typename OperationType>
    bool ThrowsRuntimeError(OperationType operation, std::string_view message)
    {
        try
        {
            (void)operation();
        }
        catch (const std::runtime_error& error)
        {
            return std::string_view{error.what()} == message;
        }

        return false;
    }

    bool TestComposedExceptions()
    {
        const auto regular = MakeRepresentation();
        const auto throwing =
            NativeRepresentation::CreateValidated<SReading, ThrowingReading>(regular.Descriptor())
                .value();

        const auto signature = MakeSignature({MakeRequirement("reading", throwing)},
                                             {MakeRequirement("result", regular)});
        const auto conditions =
            ContractConditions::Create(
                signature, {ContractCondition::Create("never_called", EConditionPhase::Invariant,
                                                      UnexpectedCondition)
                                .value()})
                .value();

        const auto bare = ContractView::Create(signature).value();
        const auto guarded =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();

        int inputCalls = 0;
        int outputCalls = 0;
        const SReading reading{2, &inputCalls};
        const SReading result{2, &outputCalls};
        const std::array inputs{Bind("reading", throwing, reading)};
        const std::array outputs{Bind("result", regular, result)};

        for (const auto view : {bare, guarded})
        {
            if (!Check(ThrowsRuntimeError([&] { return view.ValidateBefore(inputs); },
                                          "Audit validator failure") &&
                           ThrowsRuntimeError([&] { return view.ValidateAfter(inputs, outputs); },
                                              "Audit validator failure") &&
                           outputCalls == 0,
                       "Validator exception propagates before later content or conditions"))
            {
                return false;
            }
        }

        const auto regularSignature = MakeSignature({MakeRequirement("reading", regular)},
                                                    {MakeRequirement("result", regular)});

        const auto throwingConditions =
            ContractConditions::Create(
                regularSignature,
                {ContractCondition::Create("throwing", EConditionPhase::Postcondition,
                                           UnexpectedCondition)
                     .value()})
                .value();

        const auto declarations =
            ContractDeclarations::Create(regularSignature.Descriptor(),
                                         {MakeProperty(EPropertyRequirement::RequireSupport)})
                .value();

        const auto view =
            ContractView::Create(regularSignature, {.Conditions = std::cref(throwingConditions),
                                                    .Declarations = std::cref(declarations)})
                .value();

        const std::array regularInputs{Bind("reading", regular, reading)};

        return Check(inputCalls == 4 &&
                         ThrowsRuntimeError([&]
                                            { return view.ValidateAfter(regularInputs, outputs); },
                                            "Inspection executed a condition") &&
                         inputCalls == 5 && outputCalls == 1,
                     "Condition exception propagates after successful content checks") &&
               Check(ThrowsRuntimeError(
                         [&] { return view.CheckMandatoryProperties(UnexpectedAssessment); },
                         "Unexpected assessment") &&
                         inputCalls == 5 && outputCalls == 1,
                     "Assessment exception propagates independently of argument validation");
    }

    bool TestCurrentValuesAndPhases()
    {
        const auto representation = MakeRepresentation();
        const auto signature = MakeSignature({MakeRequirement("reading", representation)},
                                             {MakeRequirement("result", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature,
                {ContractCondition::Create("even", EConditionPhase::Precondition, CheckEven)
                     .value(),
                 ContractCondition::Create("exact", EConditionPhase::Postcondition, CheckResult)
                     .value()})
                .value();
        const auto view =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();

        int calls = 0;
        SReading reading{2, &calls};
        SReading result{2, &calls};
        const std::array inputs{Bind("reading", representation, reading)};
        const std::array outputs{Bind("result", representation, result)};
        const auto range = std::make_error_code(std::errc::result_out_of_range);

        if (!Check(view.ValidateBefore(inputs).has_value() && calls == 1,
                   "Initial precondition succeeds"))
        {
            return false;
        }

        reading.Value = 3;

        if (!Check(HasError(view.ValidateAfter(inputs, outputs), range) && calls == 3,
                   "Postcondition observes current input rather than an implicit snapshot"))
        {
            return false;
        }

        result.Value = 3;

        return Check(view.ValidateAfter(inputs, outputs).has_value() && calls == 5 &&
                         HasError(view.ValidateBefore(inputs), range) && calls == 6,
                     "After validation does not implicitly replay preconditions");
    }

    bool TestExtendedComposition()
    {
        constexpr std::size_t Count = 257;
        const auto representation = MakeRepresentation();

        std::vector<InformationRequirement> requirements;
        requirements.reserve(Count);

        for (std::size_t i = 0; i < Count; ++i)
        {
            requirements.emplace_back(
                MakeRequirement(std::string{"reading_"} + std::to_string(i), representation));
        }

        const auto signature = MakeSignature(std::move(requirements));
        const auto view = ContractView::Create(signature).value();

        int calls = 0;
        const SReading reading{2, &calls};

        std::vector<SNamedArgument> arguments;
        arguments.reserve(Count + 1);

        for (std::size_t i = Count; i > 0; --i)
        {
            arguments.emplace_back(Bind(signature.Inputs()[i - 1].Name(), representation, reading));
        }

        if (!Check(view.ValidateBefore(arguments, {.RequireContentValidation = true}).has_value() &&
                       calls == static_cast<int>(Count),
                   "257 named arguments in reverse declaration order are supported"))
        {
            return false;
        }

        arguments.push_back(arguments.front());

        return Check(HasError(view.ValidateBefore(arguments),
                              std::make_error_code(std::errc::invalid_argument)) &&
                         calls == static_cast<int>(Count),
                     "Late duplicate is rejected before any additional content callback");
    }
} // namespace

int main()
{
    const std::array results{TestComposition(),         TestMismatchedFacets(),
                             TestInvalidState(),        TestOptionalFacets(),
                             TestMandatoryProperties(), TestCustomExtension(),
                             TestComposedPreflight(),   TestMovedRepresentation(),
                             TestComposedExceptions(),  TestCurrentValuesAndPhases(),
                             TestExtendedComposition()};

    std::cout << "SContractFacets: size=" << sizeof(SContractFacets)
              << ", alignment=" << alignof(SContractFacets) << " bytes\n";
    std::cout << "ContractView: size=" << sizeof(ContractView)
              << ", alignment=" << alignof(ContractView) << " bytes\n";
    std::cout << "SReadingContract: size=" << sizeof(SReadingContract)
              << ", alignment=" << alignof(SReadingContract) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contract view tests passed.\n";

    return EXIT_SUCCESS;
}
