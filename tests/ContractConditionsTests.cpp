#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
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
#include <cstdint>
#include <cstdlib>
#include <expected>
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

    using ue::contract::ConditionOperation;
    using ue::contract::ContractCondition;
    using ue::contract::ContractConditions;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::EConditionPhase;
    using ue::contract::EConditionStage;
    using ue::contract::EInformationPresence;
    using ue::contract::InformationRequirement;
    using ue::contract::SConditionContext;
    using ue::contract::SNamedArgument;

    using ue::information::ContractId;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValueView;
    using ue::information::ValueView;

    template <typename ConditionType>
    concept CRvalueNameAccessible =
        requires(ConditionType&& condition) { std::move(condition).Name(); };

    template <typename ConditionsType>
    concept CRvalueConditionsAccessible =
        requires(ConditionsType&& conditions) { std::move(conditions).Conditions(); };

    template <typename SignatureType>
    concept CTemporarySignatureAccepted = requires(SignatureType&& signature) {
        ContractConditions::Create(std::move(signature), {});
    };

    static_assert(std::is_aggregate_v<SConditionContext>);
    static_assert(std::is_trivially_copyable_v<SConditionContext>);
    static_assert(!std::is_default_constructible_v<ContractCondition>);
    static_assert(std::is_copy_constructible_v<ContractCondition>);
    static_assert(std::is_nothrow_move_constructible_v<ContractCondition>);
    static_assert(!std::is_copy_assignable_v<ContractCondition>);
    static_assert(!std::is_move_assignable_v<ContractCondition>);
    static_assert(!CRvalueNameAccessible<ContractCondition>);
    static_assert(!std::is_default_constructible_v<ContractConditions>);
    static_assert(std::is_copy_constructible_v<ContractConditions>);
    static_assert(std::is_nothrow_move_constructible_v<ContractConditions>);
    static_assert(!std::is_copy_assignable_v<ContractConditions>);
    static_assert(!std::is_move_assignable_v<ContractConditions>);
    static_assert(!CRvalueConditionsAccessible<ContractConditions>);
    static_assert(!CTemporarySignatureAccepted<ContractSignature>);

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

    RepresentationDescriptor MakeDescriptor()
    {
        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("example.number").value(), {1, 0, 0})
                                  .value();

        return RepresentationDescriptor::Create(
                   RepresentationId::Parse("example.native_number").value(), {1, 0, 0}, semantic)
            .value();
    }

    NativeRepresentation MakeIntegerRepresentation()
    {
        return NativeRepresentation::Create<int>(MakeDescriptor()).value();
    }

    InformationRequirement MakeRequirement(std::string_view name,
                                           const NativeRepresentation& representation)
    {
        return InformationRequirement::Create(name, representation, EInformationPresence::Required)
            .value();
    }

    ContractSignature MakeSignature(std::vector<InformationRequirement> inputs = {},
                                    std::vector<InformationRequirement> outputs = {})
    {
        auto descriptor =
            ContractDescriptor::Create(ContractId::Parse("example.range.length").value(), {1, 0, 0})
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

    ContractCondition MakeCondition(std::string_view name, EConditionPhase phase,
                                    ConditionOperation operation)
    {
        return ContractCondition::Create(name, phase, operation).value();
    }

    TResult<void> Pass(const SConditionContext&)
    {
        return {};
    }

    const int* ReadInteger(const SNamedArgument* argument)
    {
        return argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<int>();
    }

    TResult<void> CheckRange(const SConditionContext& context)
    {
        const auto* start = ReadInteger(context.FindInput("start"));
        const auto* end = ReadInteger(context.FindInput("end"));

        if (start == nullptr || end == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (*start > *end)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> CheckLength(const SConditionContext& context)
    {
        const auto* start = ReadInteger(context.FindInput("start"));
        const auto* end = ReadInteger(context.FindInput("end"));
        const auto* length = ReadInteger(context.FindOutput("length"));

        if (context.Stage != EConditionStage::After || start == nullptr || end == nullptr ||
            length == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto expected = static_cast<std::int64_t>(*end) - static_cast<std::int64_t>(*start);

        if (expected != *length)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    struct SProbe
    {
        int Number;
        std::vector<int>* Trace;
        int Event;
    };

    TResult<void> ValidateProbe(const SProbe& probe)
    {
        probe.Trace->push_back(probe.Event);

        if (probe.Number < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    NativeRepresentation MakeProbeRepresentation()
    {
        return NativeRepresentation::CreateValidated<SProbe, ValidateProbe>(MakeDescriptor())
            .value();
    }

    template <int Event> TResult<void> Record(const SConditionContext& context)
    {
        const auto* argument = context.FindInput("value");
        const auto* probe =
            argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<SProbe>();

        if (probe == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        probe->Trace->push_back(Event);

        return {};
    }

    TResult<void> Reject(const SConditionContext& context)
    {
        const auto recorded = Record<40>(context);

        if (!recorded)
        {
            return recorded;
        }

        return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
    }

    TResult<void> Throw(const SConditionContext& context)
    {
        const auto recorded = Record<41>(context);

        if (!recorded)
        {
            return recorded;
        }

        throw std::runtime_error("Condition failure");
    }

    bool TestDefinition()
    {
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        std::string name{"valid_range"};

        auto condition = MakeCondition(name, EConditionPhase::Precondition, Pass);
        name[0] = 'x';

        auto copied = condition;
        const auto transferred = std::move(copied);

        return Check(condition.Name() == "valid_range" && transferred.HasValue() &&
                         transferred.Name() == condition.Name() &&
                         transferred.Phase() == EConditionPhase::Precondition &&
                         !copied.HasValue() && copied.Name().empty(),
                     "Conditions own their name and preserve metadata on copy and move") &&
               Check(HasError(
                         ContractCondition::Create("bad-name", EConditionPhase::Precondition, Pass),
                         invalid) &&
                         HasError(ContractCondition::Create("valid",
                                                            static_cast<EConditionPhase>(-1), Pass),
                                  invalid) &&
                         HasError(ContractCondition::Create("valid", EConditionPhase::Invariant,
                                                            nullptr),
                                  invalid),
                     "Malformed definitions are rejected");
    }

    bool TestCollection()
    {
        const auto signature = MakeSignature();
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        auto condition = MakeCondition("range", EConditionPhase::Precondition, Pass);
        const auto transferred = std::move(condition);

        const auto duplicate = ContractConditions::Create(
            signature, {transferred, MakeCondition("range", EConditionPhase::Postcondition, Pass)});

        auto conditions = ContractConditions::Create(signature, {transferred}).value();
        auto copied = conditions;
        const auto moved = std::move(copied);

        return Check(HasError(duplicate, invalid) &&
                         HasError(ContractConditions::Create(signature, {condition}), invalid),
                     "Duplicate and moved-from definitions are rejected") &&
               Check(moved.Signature() == &signature && moved.Conditions().size() == 1 &&
                         moved.Conditions().data() != conditions.Conditions().data() &&
                         !copied.HasValue() && copied.Conditions().empty(),
                     "Condition collections own definitions and borrow the exact signature");
    }

    bool TestEmptyCollection()
    {
        const auto representation = MakeIntegerRepresentation();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});
        const auto conditions = ContractConditions::Create(signature, {}).value();

        const int number = 1;
        const std::array inputs{Bind("value", representation, number)};

        return Check(conditions.Conditions().empty() &&
                         conditions.ValidateBefore(inputs).has_value() &&
                         conditions.ValidateAfter(inputs, {}).has_value(),
                     "Zero conditions are supported") &&
               Check(HasError(conditions.ValidateBefore({}),
                              std::make_error_code(std::errc::invalid_argument)),
                     "Empty condition collection still validates arguments");
    }

    bool TestRelationalPrecondition()
    {
        const auto representation = MakeIntegerRepresentation();
        const auto signature = MakeSignature(
            {MakeRequirement("start", representation), MakeRequirement("end", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature,
                {MakeCondition("ordered_range", EConditionPhase::Precondition, CheckRange)})
                .value();

        int start = 2;
        const int end = 5;
        const std::array inputs{Bind("end", representation, end),
                                Bind("start", representation, start)};

        if (!Check(conditions.ValidateBefore(inputs).has_value(),
                   "Relational precondition accepts a valid range in any argument order"))
        {
            return false;
        }

        start = 6;

        return Check(HasError(conditions.ValidateBefore(inputs),
                              std::make_error_code(std::errc::result_out_of_range)),
                     "Relational precondition rejects an inverted range") &&
               Check(conditions.ValidateAfter(inputs, {}).has_value(),
                     "Precondition is not evaluated as a postcondition");
    }

    bool TestRelationalPostcondition()
    {
        const auto representation = MakeIntegerRepresentation();
        const auto signature = MakeSignature(
            {MakeRequirement("start", representation), MakeRequirement("end", representation)},
            {MakeRequirement("length", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature,
                {MakeCondition("exact_length", EConditionPhase::Postcondition, CheckLength)})
                .value();

        const int start = 2;
        const int end = 5;
        int length = 3;
        const std::array inputs{Bind("start", representation, start),
                                Bind("end", representation, end)};
        const std::array outputs{Bind("length", representation, length)};

        if (!Check(conditions.ValidateBefore(inputs).has_value() &&
                       conditions.ValidateAfter(inputs, outputs).has_value(),
                   "Postcondition compares inputs and outputs after execution only"))
        {
            return false;
        }

        length = 4;

        return Check(HasError(conditions.ValidateAfter(inputs, outputs),
                              std::make_error_code(std::errc::result_out_of_range)),
                     "Individually valid but relationally incorrect output is rejected");
    }

    bool TestInvariant()
    {
        const auto representation = MakeIntegerRepresentation();
        const auto signature = MakeSignature(
            {MakeRequirement("start", representation), MakeRequirement("end", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature,
                {MakeCondition("range_invariant", EConditionPhase::Invariant, CheckRange)})
                .value();

        int start = 2;
        const int end = 5;
        const std::array inputs{Bind("start", representation, start),
                                Bind("end", representation, end)};

        if (!Check(conditions.ValidateBefore(inputs).has_value() &&
                       conditions.ValidateAfter(inputs, {}).has_value(),
                   "Invariant is evaluated at both boundaries"))
        {
            return false;
        }

        start = 6;
        const auto error = std::make_error_code(std::errc::result_out_of_range);

        return Check(HasError(conditions.ValidateBefore(inputs), error) &&
                         HasError(conditions.ValidateAfter(inputs, {}), error),
                     "Invariant is re-evaluated against current borrowed values");
    }

    bool TestPhaseOrder()
    {
        const auto representation = MakeProbeRepresentation();
        const auto signature = MakeSignature({MakeRequirement("value", representation)},
                                             {MakeRequirement("result", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature,
                {MakeCondition("post_first", EConditionPhase::Postcondition, Record<30>),
                 MakeCondition("pre_first", EConditionPhase::Precondition, Record<10>),
                 MakeCondition("invariant", EConditionPhase::Invariant, Record<20>),
                 MakeCondition("pre_second", EConditionPhase::Precondition, Record<11>),
                 MakeCondition("post_second", EConditionPhase::Postcondition, Record<31>)})
                .value();

        std::vector<int> trace;
        const SProbe input{1, &trace, 1};
        const SProbe output{2, &trace, 2};
        const std::array inputs{Bind("value", representation, input)};
        const std::array outputs{Bind("result", representation, output)};

        if (!Check(conditions.ValidateBefore(inputs).has_value() &&
                       trace == std::vector<int>{1, 10, 20, 11},
                   "Before: content first, then applicable conditions in declaration order"))
        {
            return false;
        }

        trace.clear();

        return Check(conditions.ValidateAfter(inputs, outputs).has_value() &&
                         trace == std::vector<int>{1, 2, 30, 20, 31},
                     "After: both contents first, then applicable conditions in declaration order");
    }

    bool TestValidationOrdering()
    {
        const auto representation = MakeProbeRepresentation();
        const auto signature = MakeSignature({MakeRequirement("value", representation)},
                                             {MakeRequirement("result", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature, {MakeCondition("trace", EConditionPhase::Invariant, Record<20>)})
                .value();

        std::vector<int> trace;
        SProbe input{1, &trace, 1};
        SProbe output{2, &trace, 2};
        const std::array inputs{Bind("value", representation, input)};
        const std::array outputs{Bind("result", representation, output)};

        if (!Check(HasError(conditions.ValidateAfter(inputs, {}),
                            std::make_error_code(std::errc::invalid_argument)) &&
                       trace.empty(),
                   "Both structures are checked before any content or condition callback"))
        {
            return false;
        }

        output.Number = -1;
        const auto rangeError = std::make_error_code(std::errc::result_out_of_range);

        if (!Check(HasError(conditions.ValidateAfter(inputs, outputs), rangeError) &&
                       trace == std::vector<int>{1, 2},
                   "Failed output content prevents all condition callbacks"))
        {
            return false;
        }

        trace.clear();
        input.Number = -1;

        return Check(HasError(conditions.ValidateBefore(inputs), rangeError) &&
                         trace == std::vector<int>{1},
                     "Failed input content prevents all condition callbacks");
    }

    bool TestConditionFailure()
    {
        const auto representation = MakeProbeRepresentation();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});

        const auto rejecting =
            ContractConditions::Create(
                signature, {MakeCondition("reject", EConditionPhase::Precondition, Reject),
                            MakeCondition("later", EConditionPhase::Precondition, Record<50>)})
                .value();

        const auto throwing =
            ContractConditions::Create(
                signature, {MakeCondition("throwing", EConditionPhase::Precondition, Throw),
                            MakeCondition("later", EConditionPhase::Precondition, Record<50>)})
                .value();

        std::vector<int> trace;
        const SProbe value{1, &trace, 1};
        const std::array inputs{Bind("value", representation, value)};

        if (!Check(HasError(rejecting.ValidateBefore(inputs),
                            std::make_error_code(std::errc::result_out_of_range)) &&
                       trace == std::vector<int>{1, 40},
                   "First condition error is propagated; later conditions are skipped"))
        {
            return false;
        }

        trace.clear();

        try
        {
            const auto result = throwing.ValidateBefore(inputs);
            (void)result;
        }
        catch (const std::runtime_error&)
        {
            return Check(trace == std::vector<int>{1, 41},
                         "Condition exception propagates; later conditions are skipped");
        }

        return Check(false, "Condition exception must not be swallowed");
    }

    bool TestMandatoryValidator()
    {
        const auto representation = NativeRepresentation::Create<SProbe>(MakeDescriptor()).value();
        const auto signature = MakeSignature({MakeRequirement("value", representation)});

        const auto conditions =
            ContractConditions::Create(
                signature, {MakeCondition("trace", EConditionPhase::Precondition, Record<20>)})
                .value();

        std::vector<int> trace;
        const SProbe value{1, &trace, 1};
        const std::array inputs{Bind("value", representation, value)};

        return Check(HasError(conditions.ValidateBefore(inputs, {.RequireContentValidation = true}),
                              std::make_error_code(std::errc::operation_not_supported)) &&
                         trace.empty(),
                     "Missing mandatory validator prevents condition evaluation") &&
               Check(conditions.ValidateBefore(inputs).has_value() && trace == std::vector<int>{20},
                     "Optional representation validation does not disable conditions");
    }

    bool TestInvalidState()
    {
        auto signature = MakeSignature();
        auto conditions = ContractConditions::Create(signature, {}).value();
        const auto movedConditions = std::move(conditions);
        const auto movedSignature = std::move(signature);
        const auto invalidState = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(!conditions.HasValue() && movedConditions.HasValue() &&
                         movedSignature.HasValue() &&
                         HasError(conditions.ValidateBefore({}), invalidState) &&
                         HasError(conditions.ValidateAfter({}, {}), invalidState) &&
                         HasError(movedConditions.ValidateBefore({}), invalidState) &&
                         HasError(movedConditions.ValidateAfter({}, {}), invalidState),
                     "Moved collections and invalid borrowed signatures reject validation") &&
               Check(HasError(ContractConditions::Create(signature, {}),
                              std::make_error_code(std::errc::invalid_argument)),
                     "Invalid signatures cannot be associated");
    }

    bool TestExtendedCollection()
    {
        const auto signature = MakeSignature();
        constexpr std::size_t Count = 129;
        std::vector<ContractCondition> definitions;
        definitions.reserve(Count);

        for (std::size_t i = 0; i < Count; ++i)
        {
            definitions.emplace_back(MakeCondition(std::string{"condition_"} + std::to_string(i),
                                                   EConditionPhase::Invariant, Pass));
        }

        const auto conditions = ContractConditions::Create(signature, std::move(definitions));

        return Check(conditions.has_value() && conditions->Conditions().size() == Count &&
                         conditions->ValidateBefore({}).has_value() &&
                         conditions->ValidateAfter({}, {}).has_value(),
                     "129 independent conditions are supported without a fixed count limit");
    }
} // namespace

int main()
{
    const std::array results{TestDefinition(),
                             TestCollection(),
                             TestEmptyCollection(),
                             TestRelationalPrecondition(),
                             TestRelationalPostcondition(),
                             TestInvariant(),
                             TestPhaseOrder(),
                             TestValidationOrdering(),
                             TestConditionFailure(),
                             TestMandatoryValidator(),
                             TestInvalidState(),
                             TestExtendedCollection()};

    std::cout << "SConditionContext: size=" << sizeof(SConditionContext)
              << ", alignment=" << alignof(SConditionContext) << " bytes\n";

    std::cout << "ContractCondition: size=" << sizeof(ContractCondition)
              << ", alignment=" << alignof(ContractCondition) << " bytes\n";

    std::cout << "ContractConditions: size=" << sizeof(ContractConditions)
              << ", alignment=" << alignof(ContractConditions) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contract condition tests passed.\n";

    return EXIT_SUCCESS;
}
