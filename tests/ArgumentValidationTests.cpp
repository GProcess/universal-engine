#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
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
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ue::EErrorCode;
    using ue::TResult;

    using ue::contract::ArgumentSequenceView;
    using ue::contract::CheckInputs;
    using ue::contract::CheckOutputs;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::EInformationPresence;
    using ue::contract::InformationRequirement;
    using ue::contract::SArgumentValidationPolicy;
    using ue::contract::SNamedArgument;
    using ue::contract::ValidateInputs;
    using ue::contract::ValidateOutputs;

    using ue::information::ContractId;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValueView;
    using ue::information::ValueView;

    static_assert(std::is_aggregate_v<SNamedArgument>);
    static_assert(std::is_trivially_copyable_v<SNamedArgument>);
    static_assert(std::is_trivially_copyable_v<ArgumentSequenceView>);
    static_assert(std::is_trivially_copyable_v<SArgumentValidationPolicy>);
    static_assert(noexcept(CheckInputs(std::declval<const ContractSignature&>(),
                                       ArgumentSequenceView{})));
    static_assert(noexcept(CheckOutputs(std::declval<const ContractSignature&>(),
                                        ArgumentSequenceView{})));

    struct SNumber
    {
        int Number;
        int* Calls;
        bool Throw = false;
    };

    TResult<void> ValidateNumber(const SNumber& number)
    {
        ++*number.Calls;

        if (number.Throw)
        {
            throw std::runtime_error("Validation failure");
        }

        if (number.Number < 0)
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

    bool HasError(const TResult<void>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    RepresentationDescriptor MakeDescriptor()
    {
        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("example.number").value(), {1, 0, 0})
                                  .value();

        return RepresentationDescriptor::Create(
                   RepresentationId::Parse("example.native_number").value(), {1, 0, 0}, semantic)
            .value();
    }

    NativeRepresentation MakeValidated()
    {
        return NativeRepresentation::CreateValidated<SNumber, ValidateNumber>(MakeDescriptor())
            .value();
    }

    template <typename ValueType> NativeRepresentation MakeUnvalidated()
    {
        return NativeRepresentation::Create<ValueType>(MakeDescriptor()).value();
    }

    InformationRequirement
    MakeRequirement(std::string_view name, const NativeRepresentation& representation,
                    EInformationPresence presence = EInformationPresence::Required)
    {
        return InformationRequirement::Create(name, representation, presence).value();
    }

    ContractSignature MakeSignature(std::vector<InformationRequirement> inputs,
                                    std::vector<InformationRequirement> outputs = {})
    {
        auto descriptor =
            ContractDescriptor::Create(ContractId::Parse("example.operation").value(), {1, 0, 0})
                .value();

        return ContractSignature::Create(std::move(descriptor), std::move(inputs),
                                         std::move(outputs))
            .value();
    }

    template <typename ValueType>
    SNamedArgument Bind(std::string_view name, const NativeRepresentation& representation,
                        const ValueType& value)
    {
        return {name, SemanticValueView::Bind(representation, ValueView::Borrow(value)).value()};
    }

    constexpr SArgumentValidationPolicy Mandatory{.RequireContentValidation = true};

    bool TestPresenceAndOrder()
    {
        const auto representation = MakeUnvalidated<int>();
        const auto signature = MakeSignature(
            {MakeRequirement("first", representation), MakeRequirement("second", representation),
             MakeRequirement("optional", representation, EInformationPresence::Optional)});

        const int first = 1;
        const int second = 2;

        const std::array reordered{Bind("second", representation, second),
                                   Bind("first", representation, first)};

        const std::array complete{reordered[0], Bind("optional", representation, first),
                                  reordered[1]};

        const auto empty = MakeSignature({});

        return Check(ValidateInputs(signature, reordered).has_value(),
                     "Order is independent and optional argument may be absent") &&
               Check(ValidateInputs(signature, complete).has_value(),
                     "Optional argument may be present") &&
               Check(ValidateInputs(empty, {}).has_value() &&
                         ValidateOutputs(empty, {}).has_value(),
                     "Empty input and output sequences are supported");
    }

    bool TestMissingAndEmpty()
    {
        const auto representation = MakeUnvalidated<int>();
        const auto signature = MakeSignature(
            {MakeRequirement("value", representation),
             MakeRequirement("optional", representation, EInformationPresence::Optional)});

        const int number = 1;
        const auto argument = Bind("value", representation, number);
        const std::array emptyRequired{SNamedArgument{"value", {}}};
        const std::array emptyOptional{argument, SNamedArgument{"optional", {}}};
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(HasError(CheckInputs(signature, {}), invalid),
                     "Missing mandatory argument is rejected") &&
               Check(HasError(CheckInputs(signature, emptyRequired), invalid),
                     "Present empty mandatory argument is rejected") &&
               Check(HasError(CheckInputs(signature, emptyOptional), invalid),
                     "Present empty optional argument is rejected");
    }

    bool TestUnknownAndDuplicate()
    {
        const auto representation = MakeValidated();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});

        int calls = 0;
        const SNumber number{1, &calls};
        const auto argument = Bind("value", representation, number);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        for (const auto name : {"unknown", "Value", ""})
        {
            const std::array arguments{argument, Bind(name, representation, number)};

            if (!Check(HasError(ValidateInputs(signature, arguments), invalid),
                       "Unknown or non-canonical argument is rejected"))
            {
                return false;
            }
        }

        const std::array duplicates{argument, argument};

        return Check(HasError(ValidateInputs(signature, duplicates), invalid),
                     "Duplicate argument is rejected") &&
               Check(calls == 0, "Structural errors execute no validator");
    }

    bool TestExactAssociation()
    {
        const auto representation = MakeUnvalidated<int>();
        const auto independent = representation;
        const auto differentType = MakeUnvalidated<double>();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});

        const int number = 1;
        const double real = 1.0;
        const std::array exact{Bind("value", representation, number)};
        const std::array other{Bind("value", independent, number)};
        const std::array different{Bind("value", differentType, real)};
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(CheckInputs(signature, exact).has_value(), "Exact association is accepted") &&
               Check(HasError(CheckInputs(signature, other), invalid),
                     "Independent association is not substituted") &&
               Check(HasError(CheckInputs(signature, different), invalid),
                     "Different native representation is rejected");
    }

    bool TestInvalidState()
    {
        auto representation = MakeUnvalidated<int>();
        auto signature = MakeSignature(
            {MakeRequirement("optional", representation, EInformationPresence::Optional)});

        const auto transferred = std::move(signature);
        const auto invalidState = ue::make_error_code(EErrorCode::InvalidState);

        if (!Check(HasError(CheckInputs(signature, {}), invalidState) &&
                       HasError(CheckOutputs(signature, {}), invalidState),
                   "Moved-from signature is rejected"))
        {
            return false;
        }

        const auto movedRepresentation = std::move(representation);

        return Check(movedRepresentation.HasValue() &&
                         HasError(CheckInputs(transferred, {}), invalidState),
                     "Invalid borrowed association is rejected even when argument is absent");
    }

    bool TestContentValidation()
    {
        const auto representation = MakeValidated();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});

        int calls = 0;
        SNumber number{1, &calls};
        const std::array arguments{Bind("value", representation, number)};

        if (!Check(CheckInputs(signature, arguments).has_value() && calls == 0,
                   "Structural inspection executes no validator") ||
            !Check(ValidateInputs(signature, arguments).has_value() && calls == 1,
                   "Available validator executes"))
        {
            return false;
        }

        number.Number = -1;

        return Check(HasError(ValidateInputs(signature, arguments),
                              std::make_error_code(std::errc::result_out_of_range)) &&
                         calls == 2,
                     "Content is revalidated and provider error is preserved");
    }

    bool TestRequiredValidator()
    {
        const auto validated = MakeValidated();
        const auto unvalidated = MakeUnvalidated<SNumber>();
        const auto signature =
            MakeSignature({MakeRequirement("first", validated),
                           MakeRequirement("second", unvalidated, EInformationPresence::Optional)});

        int calls = 0;
        const SNumber number{1, &calls};
        const auto first = Bind("first", validated, number);
        const std::array complete{first, Bind("second", unvalidated, number)};
        const std::array partial{first};
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(HasError(CheckInputs(signature, complete, Mandatory), unsupported) &&
                         HasError(ValidateInputs(signature, complete, Mandatory), unsupported) &&
                         calls == 0,
                     "Missing required validator is rejected before any callback") &&
               Check(ValidateInputs(signature, partial, Mandatory).has_value() && calls == 1,
                     "Absent optional argument needs no validator") &&
               Check(ValidateInputs(signature, complete).has_value() && calls == 2,
                     "Default policy runs available validators without requiring all");
    }

    bool TestOutputs()
    {
        const auto representation = MakeValidated();
        const auto signature = MakeSignature({}, {MakeRequirement("result", representation)});

        int calls = 0;
        SNumber number{1, &calls};
        const std::array outputs{Bind("result", representation, number)};
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        if (!Check(HasError(CheckOutputs(signature, {}), invalid) &&
                       HasError(CheckInputs(signature, outputs), invalid) && calls == 0,
                   "Output presence and direction are checked") ||
            !Check(ValidateOutputs(signature, outputs, Mandatory).has_value() && calls == 1,
                   "Output content uses the same validation mechanism"))
        {
            return false;
        }

        number.Number = -1;

        return Check(HasError(ValidateOutputs(signature, outputs),
                              std::make_error_code(std::errc::result_out_of_range)) &&
                         calls == 2,
                     "Invalid output content is rejected");
    }

    bool TestExceptionAndShortCircuit()
    {
        const auto representation = MakeValidated();
        const auto signature = MakeSignature(
            {MakeRequirement("first", representation), MakeRequirement("second", representation)});

        int firstCalls = 0;
        int secondCalls = 0;
        SNumber first{-1, &firstCalls};
        const SNumber second{1, &secondCalls};
        const std::array arguments{Bind("first", representation, first),
                                   Bind("second", representation, second)};

        if (!Check(HasError(ValidateInputs(signature, arguments),
                            std::make_error_code(std::errc::result_out_of_range)) &&
                       firstCalls == 1 && secondCalls == 0,
                   "Content validation stops at the first failure"))
        {
            return false;
        }

        first.Throw = true;

        try
        {
            const auto result = ValidateInputs(signature, arguments);
            (void)result;
        }
        catch (const std::runtime_error&)
        {
            return Check(firstCalls == 2 && secondCalls == 0,
                         "Provider exception propagates without executing later callbacks");
        }

        return Check(false, "Provider exception is not swallowed");
    }

    bool TestOptionalValue()
    {
        const auto representation = MakeUnvalidated<std::optional<int>>();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});

        const std::optional<int> emptyValue;
        const std::array arguments{Bind("value", representation, emptyValue)};

        return Check(ValidateInputs(signature, arguments).has_value(),
                     "Present native value may represent absence") &&
               Check(HasError(ValidateInputs(signature, {}),
                              std::make_error_code(std::errc::invalid_argument)),
                     "Absent argument is distinct from a present optional native value");
    }

    bool TestExtendedSequence()
    {
        const auto representation = MakeUnvalidated<int>();
        constexpr std::size_t Count = 129;

        std::vector<InformationRequirement> requirements;
        requirements.reserve(Count);

        for (std::size_t i = 0; i < Count; ++i)
        {
            requirements.emplace_back(
                MakeRequirement(std::string{"field_"} + std::to_string(i), representation));
        }

        const auto signature = MakeSignature(std::move(requirements));
        const int number = 1;
        std::vector<SNamedArgument> arguments;
        arguments.reserve(Count);

        for (std::size_t i = Count; i > 0; --i)
        {
            arguments.emplace_back(Bind(signature.Inputs()[i - 1].Name(), representation, number));
        }

        return Check(ValidateInputs(signature, arguments).has_value(),
                     "129 arguments in reverse declaration order are supported");
    }
} // namespace

int main()
{
    const std::array results{
        TestPresenceAndOrder(),  TestMissingAndEmpty(), TestUnknownAndDuplicate(),
        TestExactAssociation(),  TestInvalidState(),    TestContentValidation(),
        TestRequiredValidator(), TestOutputs(),         TestExceptionAndShortCircuit(),
        TestOptionalValue(),     TestExtendedSequence()};

    std::cout << "SNamedArgument: size=" << sizeof(SNamedArgument)
              << ", alignment=" << alignof(SNamedArgument) << " bytes\n";

    std::cout << "ArgumentSequenceView: size=" << sizeof(ArgumentSequenceView)
              << ", alignment=" << alignof(ArgumentSequenceView) << " bytes\n";

    std::cout << "SArgumentValidationPolicy: size=" << sizeof(SArgumentValidationPolicy)
              << ", alignment=" << alignof(SArgumentValidationPolicy) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All argument validation tests passed.\n";

    return EXIT_SUCCESS;
}
