#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/ConversionDescriptor.hpp>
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
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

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
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValue;
    using ue::information::SemanticValueView;
    using ue::information::Value;
    using ue::information::ValueView;

    struct SMilliseconds
    {
        int Number = 0;
        mutable int ConversionCalls = 0;
        mutable int ValidationCalls = 0;
    };

    struct SSeconds
    {
        int Number = 0;
    };

    TResult<void> ValidateMilliseconds(const SMilliseconds& value)
    {
        ++value.ValidationCalls;

        if (value.Number < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> ValidateSeconds(const SSeconds& value)
    {
        if (value.Number < 0 || value.Number > 10)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<Value> ConvertExact(const SMilliseconds& value)
    {
        ++value.ConversionCalls;

        if (value.Number % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return Value::MakeCopyable<SSeconds>(SSeconds{value.Number / 1000});
    }

    TResult<Value> ConvertWrongType(const SMilliseconds& value)
    {
        ++value.ConversionCalls;

        return Value::MakeCopyable<int>(value.Number);
    }

    TResult<Value> ConvertEmpty(const SMilliseconds& value)
    {
        ++value.ConversionCalls;

        return Value{};
    }

    TResult<Value> ConvertThrowing(const SMilliseconds& value)
    {
        ++value.ConversionCalls;

        throw std::runtime_error("Conversion failure");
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
        const auto semanticType = SemanticTypeDescriptor::Create(
                                      SemanticTypeId::Parse("example.duration").value(), {1, 0, 0})
                                      .value();

        return RepresentationDescriptor::Create(RepresentationId::Parse(representation).value(),
                                                {1, 0, 0}, semanticType)
            .value();
    }

    struct SEndpoints
    {
        NativeRepresentation Source =
            NativeRepresentation::CreateValidated<SMilliseconds, ValidateMilliseconds>(
                MakeDescriptor("example.milliseconds"))
                .value();

        NativeRepresentation Target =
            NativeRepresentation::CreateValidated<SSeconds, ValidateSeconds>(
                MakeDescriptor("example.seconds"))
                .value();
    };

    ConversionDescriptor
    MakeDefinition(const SEndpoints& endpoints,
                   EConversionPreservation preservation = EConversionPreservation::Lossless)
    {
        return ConversionDescriptor::Create(
                   ConversionId::Parse("example.milliseconds_to_seconds").value(), {1, 0, 0},
                   endpoints.Source, endpoints.Target,
                   {preservation, EConversionReversibility::Undetermined})
            .value();
    }

    NativeConversion
    MakeConversion(const SEndpoints& endpoints,
                   EConversionPreservation preservation = EConversionPreservation::Lossless)
    {
        return NativeConversion::Create<SMilliseconds, SSeconds, ConvertExact>(
                   MakeDefinition(endpoints, preservation))
            .value();
    }

    static_assert(!std::is_default_constructible_v<NativeConversion>);

    static_assert(std::is_copy_constructible_v<NativeConversion>);

    static_assert(std::is_nothrow_move_constructible_v<NativeConversion>);

    static_assert(!std::is_copy_assignable_v<NativeConversion>);

    static_assert(!std::is_move_assignable_v<NativeConversion>);

    bool TestSuccessfulConversion()
    {
        const SEndpoints endpoints;

        const auto converter = MakeConversion(endpoints);

        const SMilliseconds milliseconds{5000};

        const auto source =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(milliseconds)).value();

        if (!Check(milliseconds.ConversionCalls == 0 && milliseconds.ValidationCalls == 0,
                   "Binding does not invoke conversion or validation"))
        {
            return false;
        }

        const auto converted = converter.Convert(source);

        if (!Check(converted.has_value(), "Exact conversion succeeds"))
        {
            return false;
        }

        const auto* seconds = converted->AsReadOnly().NativeView().TryGet<SSeconds>();

        return Check(seconds != nullptr && seconds->Number == 5,
                     "Exact conversion produces five seconds") &&
               Check(converted->Association() == &endpoints.Target,
                     "Target association is preserved") &&
               Check(converted->CanClone(), "Provider cloning policy is preserved") &&
               Check(milliseconds.Number == 5000, "Source content is retained") &&
               Check(milliseconds.ConversionCalls == 1, "Converter is invoked exactly once") &&
               Check(milliseconds.ValidationCalls == 1, "Source validator is invoked exactly once");
    }

    bool TestFactoryTypeChecks()
    {
        const SEndpoints endpoints;

        const auto wrongSource =
            ConversionDescriptor::Create(ConversionId::Parse("example.wrong_source").value(),
                                         {1, 0, 0}, endpoints.Target, endpoints.Target)
                .value();

        const auto first =
            NativeConversion::Create<SMilliseconds, SSeconds, ConvertExact>(wrongSource);

        const auto second =
            NativeConversion::Create<SMilliseconds, int, ConvertExact>(MakeDefinition(endpoints));

        return Check(HasError(first, std::errc::invalid_argument),
                     "Incorrect source type is rejected") &&
               Check(HasError(second, std::errc::invalid_argument),
                     "Incorrect target type is rejected");
    }

    bool TestSourceAssociationChecks()
    {
        const SEndpoints endpoints;

        const auto converter = MakeConversion(endpoints);

        const auto independentSource = endpoints.Source;

        const SMilliseconds milliseconds{5000};

        const auto source =
            SemanticValueView::Bind(independentSource, ValueView::Borrow(milliseconds)).value();

        const auto result = converter.Convert(source);

        const auto empty = converter.Convert(SemanticValueView{});

        return Check(HasError(result, std::errc::invalid_argument),
                     "Independent source association is rejected") &&
               Check(HasError(empty, std::errc::invalid_argument),
                     "Empty semantic source is rejected") &&
               Check(milliseconds.ConversionCalls == 0 && milliseconds.ValidationCalls == 0,
                     "Rejected source invokes no provider operation");
    }

    bool TestRestrictivePreservation()
    {
        const SEndpoints endpoints;

        const SMilliseconds milliseconds{5000};

        const auto source =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(milliseconds)).value();

        constexpr EConversionPreservation Preservations[]{EConversionPreservation::Undetermined,
                                                          EConversionPreservation::Lossy,
                                                          EConversionPreservation::Conditional};

        for (const auto preservation : Preservations)
        {
            const auto converter = MakeConversion(endpoints, preservation);

            const auto result = converter.Convert(source);

            if (!Check(HasError(result, std::errc::operation_not_supported),
                       "Unsupported preservation guarantee is rejected"))
            {
                return false;
            }
        }

        return Check(milliseconds.ConversionCalls == 0 && milliseconds.ValidationCalls == 0,
                     "Preservation rejection precedes provider execution");
    }

    bool TestValidationFailures()
    {
        const SEndpoints endpoints;

        const auto converter = MakeConversion(endpoints);

        const SMilliseconds invalidSource{-1000};

        const auto firstSource =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(invalidSource)).value();

        const auto first = converter.Convert(firstSource);

        if (!Check(HasError(first, std::errc::result_out_of_range),
                   "Source validation error is preserved") ||
            !Check(invalidSource.ValidationCalls == 1, "Source validator is invoked") ||
            !Check(invalidSource.ConversionCalls == 0, "Invalid source prevents conversion"))
        {
            return false;
        }

        const SMilliseconds invalidTarget{11000};

        const auto secondSource =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(invalidTarget)).value();

        const auto second = converter.Convert(secondSource);

        return Check(HasError(second, std::errc::result_out_of_range),
                     "Invalid target content is rejected") &&
               Check(invalidTarget.ConversionCalls == 1,
                     "Target validation occurs after conversion");
    }

    bool TestConversionFailure()
    {
        const SEndpoints endpoints;

        const auto converter = MakeConversion(endpoints);

        const SMilliseconds milliseconds{1750};

        const auto source =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(milliseconds)).value();

        const auto result = converter.Convert(source);

        return Check(HasError(result, std::errc::result_out_of_range),
                     "Non-exact input is rejected by the converter") &&
               Check(milliseconds.ConversionCalls == 1,
                     "Converter determines its supported domain") &&
               Check(milliseconds.Number == 1750, "Failed conversion retains source content");
    }

    bool TestInvalidOutput()
    {
        const SEndpoints endpoints;

        const auto wrongType = NativeConversion::Create<SMilliseconds, SSeconds, ConvertWrongType>(
                                   MakeDefinition(endpoints))
                                   .value();

        const auto emptyValue = NativeConversion::Create<SMilliseconds, SSeconds, ConvertEmpty>(
                                    MakeDefinition(endpoints))
                                    .value();

        const SMilliseconds milliseconds{5000};

        const auto source =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(milliseconds)).value();

        const auto first = wrongType.Convert(source);

        const auto second = emptyValue.Convert(source);

        return Check(HasError(first, std::errc::invalid_argument),
                     "Incorrect native output is rejected") &&
               Check(HasError(second, std::errc::invalid_argument),
                     "Empty native output is rejected") &&
               Check(milliseconds.ConversionCalls == 2,
                     "Both output-producing operations were invoked");
    }

    bool TestOwnedSource()
    {
        const SEndpoints endpoints;

        const auto converter = MakeConversion(endpoints);

        const auto owner =
            SemanticValue::Bind(endpoints.Source,
                                Value::MakeCopyable<SMilliseconds>(SMilliseconds{5000}))
                .value();

        const auto* original = owner.AsReadOnly().NativeView().TryGet<SMilliseconds>();

        const auto converted = converter.Convert(owner.AsReadOnly());

        return Check(converted.has_value(), "Owned information can be converted") &&
               Check(owner.HasValue(), "Source ownership is retained") &&
               Check(original != nullptr &&
                         owner.AsReadOnly().NativeView().TryGet<SMilliseconds>() == original,
                     "Source native address remains stable") &&
               Check(original->Number == 5000, "Source native content remains accessible");
    }

    bool TestConversionLifetime()
    {
        const SEndpoints endpoints;

        auto original = MakeConversion(endpoints);

        const auto copied = original;

        const auto moved = std::move(original);

        const SMilliseconds milliseconds{5000};

        const auto source =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(milliseconds)).value();

        const auto invalid = original.Convert(source);

        const auto first = copied.Convert(source);

        const auto second = moved.Convert(source);

        return Check(!original.HasValue(), "Moved converter becomes empty") &&
               Check(!invalid &&
                         invalid.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Moved converter cannot execute") &&
               Check(first.has_value(), "Copied converter remains operational") &&
               Check(second.has_value(), "Moved destination remains operational") &&
               Check(copied.Descriptor().MatchesEndpoints(endpoints.Source, endpoints.Target),
                     "Copy preserves the original endpoints");
    }

    bool TestConversionException()
    {
        const SEndpoints endpoints;

        const auto converter = NativeConversion::Create<SMilliseconds, SSeconds, ConvertThrowing>(
                                   MakeDefinition(endpoints))
                                   .value();

        const SMilliseconds milliseconds{5000};

        const auto source =
            SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(milliseconds)).value();

        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto converted = converter.Convert(source);
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        return Check(exceptionCaught, "Native conversion exception is propagated") &&
               Check(milliseconds.ConversionCalls == 1, "Throwing converter is invoked once") &&
               Check(source.HasValue(), "Source remains bound after the exception");
    }
} // namespace

int main()
{
    const bool successPassed = TestSuccessfulConversion();
    const bool factoryPassed = TestFactoryTypeChecks();
    const bool sourcePassed = TestSourceAssociationChecks();
    const bool preservationPassed = TestRestrictivePreservation();
    const bool validationPassed = TestValidationFailures();
    const bool failurePassed = TestConversionFailure();
    const bool outputPassed = TestInvalidOutput();
    const bool ownerPassed = TestOwnedSource();
    const bool lifetimePassed = TestConversionLifetime();
    const bool exceptionPassed = TestConversionException();

    std::cout << "NativeConversion: size=" << sizeof(NativeConversion)
              << ", alignment=" << alignof(NativeConversion) << " bytes\n";

    if (!successPassed || !factoryPassed || !sourcePassed || !preservationPassed ||
        !validationPassed || !failurePassed || !outputPassed || !ownerPassed || !lifetimePassed ||
        !exceptionPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All native conversion tests passed.\n";

    return EXIT_SUCCESS;
}
