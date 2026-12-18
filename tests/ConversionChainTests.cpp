#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ue::TResult;

    using ue::information::AssessConversionPath;
    using ue::information::CompareRepresentations;
    using ue::information::ConversionDescriptor;
    using ue::information::ConversionId;
    using ue::information::ConversionPathView;
    using ue::information::ConvertChain;
    using ue::information::ECompatibility;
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

    struct SStatistics
    {
        int FirstCalls = 0;
        int SecondCalls = 0;
        int RepeatCalls = 0;
        int AssessmentCalls = 0;
        int ValidationCalls = 0;

        int LiveIntermediate = 0;
        int PeakLiveIntermediate = 0;
        int DestroyedIntermediate = 0;
    };

    struct SInput
    {
        int Number = 0;
        SStatistics* Statistics = nullptr;
    };

    struct STrackedSeconds
    {
        STrackedSeconds(int number, SStatistics& statistics) noexcept
            : Number(number), Statistics(&statistics)
        {
            ++Statistics->LiveIntermediate;
            if (Statistics->LiveIntermediate > Statistics->PeakLiveIntermediate)
            {
                Statistics->PeakLiveIntermediate = Statistics->LiveIntermediate;
            }
        }

        STrackedSeconds(const STrackedSeconds&) = delete;
        STrackedSeconds(STrackedSeconds&&) = delete;

        STrackedSeconds& operator=(const STrackedSeconds&) = delete;

        STrackedSeconds& operator=(STrackedSeconds&&) = delete;

        ~STrackedSeconds() noexcept
        {
            --Statistics->LiveIntermediate;
            ++Statistics->DestroyedIntermediate;
        }

        int Number;
        SStatistics* Statistics;
    };

    struct SOutput
    {
        int Number = 0;
    };

    constexpr SConversionGuarantees ExactGuarantees{EConversionPreservation::Lossless,
                                                    EConversionReversibility::Reversible};

    constexpr SConversionGuarantees LossyGuarantees{EConversionPreservation::Lossy,
                                                    EConversionReversibility::Irreversible};

    constexpr SConversionGuarantees ConditionalGuarantees{EConversionPreservation::Conditional,
                                                          EConversionReversibility::Conditional};

    static_assert(std::is_trivially_copyable_v<ConversionPathView>);

    static_assert(!std::is_copy_constructible_v<STrackedSeconds>);

    static_assert(!std::is_move_constructible_v<STrackedSeconds>);

    TResult<Value> ConvertFirst(const SInput& input)
    {
        ++input.Statistics->FirstCalls;

        if (input.Number % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return Value::Make<STrackedSeconds>(input.Number / 1000, *input.Statistics);
    }

    TResult<Value> ConvertSecondExact(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->SecondCalls;

        if (seconds.Number % 60 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return Value::MakeCopyable<SOutput>(SOutput{seconds.Number / 60});
    }

    TResult<Value> ConvertSecondTruncated(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->SecondCalls;

        return Value::MakeCopyable<SOutput>(SOutput{seconds.Number / 60});
    }

    TResult<Value> ConvertSecondThrowing(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->SecondCalls;

        throw std::runtime_error("Intermediate conversion failure");
    }

    TResult<SConversionGuarantees> AssessSecond(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->AssessmentCalls;

        return seconds.Number % 60 == 0 ? ExactGuarantees : LossyGuarantees;
    }

    TResult<Value> ConvertRepeatedSeconds(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->RepeatCalls;

        return Value::Make<STrackedSeconds>(seconds.Number, *seconds.Statistics);
    }

    TResult<void> ValidateIntermediate(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->ValidationCalls;

        return {};
    }

    TResult<void> RejectIntermediate(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->ValidationCalls;

        return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
    }

    TResult<void> ThrowIntermediateValidation(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->ValidationCalls;

        throw std::runtime_error("Intermediate validation failure");
    }

    TResult<SConversionGuarantees> AssessSecondThrowing(const STrackedSeconds& seconds)
    {
        ++seconds.Statistics->AssessmentCalls;

        throw std::runtime_error("Intermediate assessment failure");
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

    bool NoOperationsExecuted(const SStatistics& statistics) noexcept
    {
        return statistics.FirstCalls == 0 && statistics.SecondCalls == 0 &&
               statistics.RepeatCalls == 0 && statistics.AssessmentCalls == 0 &&
               statistics.ValidationCalls == 0 && statistics.LiveIntermediate == 0 &&
               statistics.PeakLiveIntermediate == 0 && statistics.DestroyedIntermediate == 0;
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
        NativeRepresentation Source =
            NativeRepresentation::Create<SInput>(MakeDescriptor("example.milliseconds")).value();

        NativeRepresentation Intermediate =
            NativeRepresentation::Create<STrackedSeconds>(MakeDescriptor("example.seconds"))
                .value();

        NativeRepresentation Target =
            NativeRepresentation::Create<SOutput>(MakeDescriptor("example.minutes")).value();
    };

    ConversionDescriptor MakeDefinition(std::string_view identity,
                                        const NativeRepresentation& source,
                                        const NativeRepresentation& target,
                                        SConversionGuarantees guarantees)
    {
        return ConversionDescriptor::Create(ConversionId::Parse(identity).value(), {1, 0, 0},
                                            source, target, guarantees)
            .value();
    }

    NativeConversion MakeFirst(const SEndpoints& endpoints)
    {
        return NativeConversion::Create<SInput, STrackedSeconds, ConvertFirst>(
                   MakeDefinition("example.milliseconds_to_seconds", endpoints.Source,
                                  endpoints.Intermediate, ExactGuarantees))
            .value();
    }

    template <TResult<Value> (&Converter)(const STrackedSeconds&) = ConvertSecondExact>
    NativeConversion MakeSecond(const SEndpoints& endpoints,
                                std::string_view identity = "example.exact_seconds_to_minutes",
                                SConversionGuarantees guarantees = ExactGuarantees)
    {
        return NativeConversion::Create<STrackedSeconds, SOutput, Converter>(
                   MakeDefinition(identity, endpoints.Intermediate, endpoints.Target, guarantees))
            .value();
    }

    NativeConversion MakeConditionalSecond(const SEndpoints& endpoints)
    {
        return NativeConversion::CreateAssessed<STrackedSeconds, SOutput, ConvertSecondTruncated,
                                                AssessSecond>(
                   MakeDefinition("example.conditional_seconds_to_minutes", endpoints.Intermediate,
                                  endpoints.Target, ConditionalGuarantees))
            .value();
    }

    SemanticValueView BindInput(const SEndpoints& endpoints, const SInput& input)
    {
        return SemanticValueView::Bind(endpoints.Source, ValueView::Borrow(input)).value();
    }

    bool TestSuccessfulChain()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);
        const auto second = MakeSecond(endpoints);

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto source = BindInput(endpoints, input);

        const auto direct = CompareRepresentations(endpoints.Source, endpoints.Target);

        const auto assessment = AssessConversionPath(endpoints.Source, endpoints.Target, path);

        if (!Check(direct && direct->DirectCompatibility == ECompatibility::Incompatible,
                   "Direct representation compatibility is absent") ||
            !Check(assessment && *assessment == ECompatibility::Adaptable,
                   "Explicit conversion path establishes adaptability") ||
            !Check(NoOperationsExecuted(statistics),
                   "Path assessment invokes no provider operation"))
        {
            return false;
        }

        const auto result = ConvertChain(source, endpoints.Target, path,
                                         SConversionPolicy{.RequireReversible = true});

        if (!Check(result.has_value(), "Conversion chain succeeds"))
        {
            return false;
        }

        const auto* output = result->AsReadOnly().NativeView().TryGet<SOutput>();

        return Check(output != nullptr && output->Number == 2,
                     "120000 milliseconds become two minutes") &&
               Check(result->Association() == &endpoints.Target, "Final association is correct") &&
               Check(result->CanClone(), "Final native clone policy is preserved") &&
               Check(input.Number == 120000, "Source content is preserved") &&
               Check(statistics.FirstCalls == 1 && statistics.SecondCalls == 1,
                     "Every conversion executes exactly once") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                     "Intermediate object is destroyed exactly once");
    }

    bool TestLongChain()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);
        const auto second = MakeSecond(endpoints);

        const auto repeat =
            NativeConversion::Create<STrackedSeconds, STrackedSeconds, ConvertRepeatedSeconds>(
                MakeDefinition("example.reconstruct_seconds", endpoints.Intermediate,
                               endpoints.Intermediate, ExactGuarantees))
                .value();

        constexpr int RepeatCount = 64;

        std::vector<std::reference_wrapper<const NativeConversion>> path;

        path.reserve(static_cast<std::size_t>(RepeatCount) + 2);

        path.emplace_back(first);

        for (int i = 0; i < RepeatCount; ++i)
        {
            path.emplace_back(repeat);
        }

        path.emplace_back(second);

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto result = ConvertChain(BindInput(endpoints, input), endpoints.Target, path);

        if (!Check(result.has_value(), "Long conversion chain succeeds"))
        {
            return false;
        }

        const auto* output = result->AsReadOnly().NativeView().TryGet<SOutput>();

        return Check(output != nullptr && output->Number == 2,
                     "Long chain preserves the expected information") &&
               Check(statistics.FirstCalls == 1 && statistics.SecondCalls == 1 &&
                         statistics.RepeatCalls == RepeatCount,
                     "Every explicitly selected conversion executes") &&
               Check(statistics.PeakLiveIntermediate == 2,
                     "Only two tracked intermediate objects coexist") &&
               Check(statistics.LiveIntermediate == 0, "No tracked intermediate object remains") &&
               Check(statistics.DestroyedIntermediate == RepeatCount + 1,
                     "Every tracked intermediate is destroyed once") &&
               Check(result->Association() == &endpoints.Target,
                     "Long chain preserves the final association");
    }

    bool TestDisconnectedChain()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);

        const std::array disconnected{std::cref(first), std::cref(first)};

        const std::array incomplete{std::cref(first)};

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto source = BindInput(endpoints, input);

        const auto assessment =
            AssessConversionPath(endpoints.Source, endpoints.Target, disconnected);

        const auto result = ConvertChain(source, endpoints.Target, disconnected);

        const auto wrongTarget = ConvertChain(source, endpoints.Target, incomplete);

        return Check(HasError(assessment, std::errc::invalid_argument),
                     "Disconnected path cannot establish adaptability") &&
               Check(HasError(result, std::errc::invalid_argument),
                     "Disconnected chain is rejected") &&
               Check(HasError(wrongTarget, std::errc::invalid_argument),
                     "Incorrect final endpoint is rejected") &&
               Check(NoOperationsExecuted(statistics), "Entire path is checked before conversion");
    }

    bool TestIndependentAssociation()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);

        const auto independent = endpoints.Intermediate;

        const auto second = NativeConversion::Create<STrackedSeconds, SOutput, ConvertSecondExact>(
                                MakeDefinition("example.independent_seconds_to_minutes",
                                               independent, endpoints.Target, ExactGuarantees))
                                .value();

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto result = ConvertChain(BindInput(endpoints, input), endpoints.Target, path);

        return Check(HasError(result, std::errc::invalid_argument),
                     "Independent intermediate association is rejected") &&
               Check(NoOperationsExecuted(statistics),
                     "Matching metadata does not permit implicit binding");
    }

    bool TestPolicyPreflight()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);

        const auto second = MakeSecond<ConvertSecondTruncated>(
            endpoints, "example.truncated_seconds_to_minutes", LossyGuarantees);

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{61000, &statistics};

        const auto source = BindInput(endpoints, input);

        const auto rejected = ConvertChain(source, endpoints.Target, path);

        if (!Check(HasError(rejected, std::errc::operation_not_supported),
                   "Later declared loss rejects entire chain") ||
            !Check(NoOperationsExecuted(statistics),
                   "Later policy rejection prevents first conversion"))
        {
            return false;
        }

        const auto accepted =
            ConvertChain(source, endpoints.Target, path, SConversionPolicy{.AllowLossy = true});

        if (!Check(accepted.has_value(), "Explicitly accepted loss permits composition"))
        {
            return false;
        }

        const auto* output = accepted->AsReadOnly().NativeView().TryGet<SOutput>();

        return Check(output != nullptr && output->Number == 1,
                     "Accepted chain produces one minute") &&
               Check(statistics.FirstCalls == 1 && statistics.SecondCalls == 1,
                     "Both accepted operations execute once") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                     "Accepted chain releases intermediate ownership");
    }

    bool TestConditionalIntermediate()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);
        const auto second = MakeConditionalSecond(endpoints);

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{61000, &statistics};

        const auto source = BindInput(endpoints, input);

        const auto assessment = AssessConversionPath(endpoints.Source, endpoints.Target, path);

        if (!Check(assessment && *assessment == ECompatibility::Adaptable,
                   "Conditional path is structurally available") ||
            !Check(NoOperationsExecuted(statistics),
                   "Path assessment does not evaluate conditions"))
        {
            return false;
        }

        const auto rejected = ConvertChain(source, endpoints.Target, path);

        if (!Check(HasError(rejected, std::errc::operation_not_supported),
                   "Intermediate conditional loss is rejected") ||
            !Check(statistics.FirstCalls == 1 && statistics.AssessmentCalls == 1 &&
                       statistics.SecondCalls == 0,
                   "Condition is evaluated on actual intermediate value") ||
            !Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                   "Rejected intermediate object is released"))
        {
            return false;
        }

        const auto accepted =
            ConvertChain(source, endpoints.Target, path, SConversionPolicy{.AllowLossy = true});

        const auto irreversible =
            ConvertChain(source, endpoints.Target, path,
                         SConversionPolicy{.AllowLossy = true, .RequireReversible = true});

        return Check(accepted.has_value(), "Explicit conditional loss is accepted") &&
               Check(HasError(irreversible, std::errc::operation_not_supported),
                     "Required reversibility rejects conditional loss") &&
               Check(statistics.FirstCalls == 3 && statistics.AssessmentCalls == 3 &&
                         statistics.SecondCalls == 1,
                     "Only accepted conditional conversion executes") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 3,
                     "All intermediate objects are released");
    }

    bool TestMissingMandatoryValidation()
    {
        const SEndpoints endpoints;

        const auto validatedIntermediate =
            NativeRepresentation::CreateValidated<STrackedSeconds, ValidateIntermediate>(
                MakeDescriptor("example.seconds"))
                .value();

        const auto first =
            NativeConversion::Create<SInput, STrackedSeconds, ConvertFirst>(
                MakeDefinition("example.validated_milliseconds_to_seconds", endpoints.Source,
                               validatedIntermediate, ExactGuarantees))
                .value();

        const auto second =
            NativeConversion::Create<STrackedSeconds, SOutput, ConvertSecondExact>(
                MakeDefinition("example.seconds_to_unvalidated_minutes", validatedIntermediate,
                               endpoints.Target, ExactGuarantees))
                .value();

        const std::array path{std::cref(first), std::cref(second)};

        constexpr SConversionPolicy Policy{.RequireTargetValidation = true};

        const auto firstRequirements = first.CheckRequirements(Policy);

        const auto secondRequirements = second.CheckRequirements(Policy);

        if (!Check(firstRequirements.has_value(),
                   "First step satisfies the mandatory validation policy") ||
            !Check(HasError(secondRequirements, std::errc::operation_not_supported),
                   "Later step cannot satisfy mandatory validation"))
        {
            return false;
        }

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto result =
            ConvertChain(BindInput(endpoints, input), endpoints.Target, path, Policy);

        return Check(HasError(result, std::errc::operation_not_supported),
                     "Unavailable later validator rejects the chain") &&
               Check(NoOperationsExecuted(statistics),
                     "Later validation requirement prevents all execution");
    }

    bool TestIntermediateFailure()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);
        const auto second = MakeSecond(endpoints);

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{61000, &statistics};

        const auto result = ConvertChain(BindInput(endpoints, input), endpoints.Target, path);

        return Check(HasError(result, std::errc::result_out_of_range),
                     "Intermediate conversion error is preserved") &&
               Check(statistics.FirstCalls == 1 && statistics.SecondCalls == 1,
                     "Both applicable operations were attempted") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                     "Failure releases intermediate ownership") &&
               Check(input.Number == 61000, "Failure preserves source content");
    }

    bool TestIntermediateException()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);

        const auto second =
            MakeSecond<ConvertSecondThrowing>(endpoints, "example.throwing_seconds_to_minutes");

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{120000, &statistics};

        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto result =
                ConvertChain(BindInput(endpoints, input), endpoints.Target, path);
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        return Check(exceptionCaught, "Native exception is propagated") &&
               Check(statistics.FirstCalls == 1 && statistics.SecondCalls == 1,
                     "Throwing conversion is invoked once") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                     "Exception unwinding releases intermediate object");
    }

    bool TestInvalidInputs()
    {
        const SEndpoints endpoints;

        auto first = MakeFirst(endpoints);

        const auto moved = std::move(first);

        const auto second = MakeSecond(endpoints);

        const std::array invalidPath{std::cref(first), std::cref(second)};

        const std::array validPath{std::cref(moved), std::cref(second)};

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto source = BindInput(endpoints, input);

        const auto absentPath =
            AssessConversionPath(endpoints.Source, endpoints.Target, ConversionPathView{});

        const auto emptyPath = ConvertChain(source, endpoints.Target, ConversionPathView{});

        const auto emptySource = ConvertChain(SemanticValueView{}, endpoints.Target, validPath);

        const auto invalidConverter = ConvertChain(source, endpoints.Target, invalidPath);

        return Check(absentPath && *absentPath == ECompatibility::Undetermined,
                     "Absent path does not establish incompatibility") &&
               Check(HasError(emptyPath, std::errc::invalid_argument),
                     "Empty conversion execution is rejected") &&
               Check(HasError(emptySource, std::errc::invalid_argument),
                     "Empty source is rejected") &&
               Check(!invalidConverter && invalidConverter.error() ==
                                              ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Moved-from converter is rejected") &&
               Check(NoOperationsExecuted(statistics),
                     "Invalid inputs invoke no provider operations");
    }

    bool TestTargetValidationCleanup()
    {
        const SEndpoints endpoints;

        const auto rejectedTarget =
            NativeRepresentation::CreateValidated<STrackedSeconds, RejectIntermediate>(
                MakeDescriptor("example.rejected_seconds"))
                .value();

        const auto throwingTarget =
            NativeRepresentation::CreateValidated<STrackedSeconds, ThrowIntermediateValidation>(
                MakeDescriptor("example.throwing_seconds"))
                .value();

        const auto rejectingConverter =
            NativeConversion::Create<SInput, STrackedSeconds, ConvertFirst>(
                MakeDefinition("example.rejected_conversion", endpoints.Source, rejectedTarget,
                               ExactGuarantees))
                .value();

        const auto throwingConverter =
            NativeConversion::Create<SInput, STrackedSeconds, ConvertFirst>(
                MakeDefinition("example.throwing_validation", endpoints.Source, throwingTarget,
                               ExactGuarantees))
                .value();

        SStatistics statistics;
        const SInput input{120000, &statistics};

        const auto source = BindInput(endpoints, input);

        const auto rejected = rejectingConverter.Convert(source);

        if (!Check(HasError(rejected, std::errc::result_out_of_range),
                   "Target validation failure is propagated") ||
            !Check(statistics.FirstCalls == 1 && statistics.ValidationCalls == 1,
                   "Target validation follows conversion") ||
            !Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                   "Rejected target object is destroyed"))
        {
            return false;
        }

        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto converted = throwingConverter.Convert(source);
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        return Check(exceptionCaught, "Target validation exception is propagated") &&
               Check(statistics.FirstCalls == 2 && statistics.ValidationCalls == 2,
                     "Both target validation operations were invoked") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 2,
                     "Every produced object is destroyed exactly once") &&
               Check(source.NativeView().TryGet<SInput>() == &input && input.Number == 120000,
                     "Source remains accessible after target failures");
    }

    bool TestAssessmentException()
    {
        const SEndpoints endpoints;

        const auto first = MakeFirst(endpoints);

        const auto second =
            NativeConversion::CreateAssessed<STrackedSeconds, SOutput, ConvertSecondTruncated,
                                             AssessSecondThrowing>(
                MakeDefinition("example.throwing_assessment", endpoints.Intermediate,
                               endpoints.Target, ConditionalGuarantees))
                .value();

        const std::array path{std::cref(first), std::cref(second)};

        SStatistics statistics;
        const SInput input{120000, &statistics};

        bool exceptionCaught = false;

        try
        {
            [[maybe_unused]] const auto result =
                ConvertChain(BindInput(endpoints, input), endpoints.Target, path);
        }
        catch (const std::runtime_error&)
        {
            exceptionCaught = true;
        }

        return Check(exceptionCaught, "Assessment exception is propagated") &&
               Check(statistics.FirstCalls == 1 && statistics.AssessmentCalls == 1 &&
                         statistics.SecondCalls == 0,
                     "Failed assessment prevents its conversion") &&
               Check(statistics.LiveIntermediate == 0 && statistics.DestroyedIntermediate == 1,
                     "Assessment exception releases the intermediate") &&
               Check(input.Number == 120000, "Original source content is retained");
    }
} // namespace

int main()
{
    const bool successPassed = TestSuccessfulChain();
    const bool longPassed = TestLongChain();
    const bool disconnectedPassed = TestDisconnectedChain();
    const bool independentPassed = TestIndependentAssociation();
    const bool policyPassed = TestPolicyPreflight();
    const bool conditionalPassed = TestConditionalIntermediate();
    const bool validationPassed = TestMissingMandatoryValidation();
    const bool failurePassed = TestIntermediateFailure();
    const bool exceptionPassed = TestIntermediateException();
    const bool invalidPassed = TestInvalidInputs();
    const bool targetCleanupPassed = TestTargetValidationCleanup();
    const bool assessmentExceptionPassed = TestAssessmentException();

    std::cout << "ConversionPathView: size=" << sizeof(ConversionPathView)
              << ", alignment=" << alignof(ConversionPathView) << " bytes\n";

    if (!successPassed || !longPassed || !disconnectedPassed || !independentPassed ||
        !policyPassed || !conditionalPassed || !validationPassed || !failurePassed ||
        !exceptionPassed || !invalidPassed || !targetCleanupPassed || !assessmentExceptionPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All conversion chain tests passed.\n";

    return EXIT_SUCCESS;
}
