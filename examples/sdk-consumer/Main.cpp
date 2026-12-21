#include "DynamicFoundation.hpp"
#include "ExecutionInteraction.hpp"
#include <ue/Version.hpp>
#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionQuery.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/execution/ByteStream.hpp>
#include <ue/execution/Cancellation.hpp>
#include <ue/execution/Completion.hpp>
#include <ue/execution/ConditionWait.hpp>
#include <ue/execution/EventSource.hpp>
#include <ue/execution/ExecutionContextView.hpp>
#include <ue/execution/ExecutionLifecycle.hpp>
#include <ue/execution/ExecutionWorker.hpp>
#include <ue/execution/FlowControl.hpp>
#include <ue/execution/MessageChannel.hpp>
#include <ue/execution/Temporal.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>
#include <ue/invocation/InvocationOutputs.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <array>
#include <chrono>
#include <compare>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace
{
    struct SPositiveDuration
    {
        std::int64_t Milliseconds = 0;
    };

    ue::TResult<void> CheckProtectedFileTarget(const ue::authority::FileReadAccess& target)
    {
        if (!target.IsValid())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    ue::TResult<void> ReadProtectedFileTarget(ue::authority::FileReadAccess& target,
                                              const std::span<char>& destination,
                                              std::size_t& count)
    {
        const auto result = target.Read(destination);

        if (!result)
        {
            return std::unexpected(result.error());
        }

        count = *result;
        return {};
    }

    ue::TResult<void> ValidatePositiveDuration(const SPositiveDuration& value)
    {
        if (value.Milliseconds < 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    ue::TResult<ue::information::Value> ConvertExactDuration(const std::int64_t& milliseconds)
    {
        if (milliseconds < -1'000'000'000 || milliseconds > 1'000'000'000 ||
            milliseconds % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const std::int64_t wholeSeconds = milliseconds / 1000;

        return ue::information::Value::MakeCopyable<double>(static_cast<double>(wholeSeconds));
    }

    ue::TResult<ue::information::SConversionGuarantees>
    AssessDuration(const std::int64_t& milliseconds)
    {
        using ue::information::EConversionPreservation;
        using ue::information::EConversionReversibility;
        using ue::information::SConversionGuarantees;

        if (milliseconds < -1'000'000'000 || milliseconds > 1'000'000'000)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        if (milliseconds % 1000 == 0)
        {
            return SConversionGuarantees{EConversionPreservation::Lossless,
                                         EConversionReversibility::Reversible};
        }

        return SConversionGuarantees{EConversionPreservation::Lossy,
                                     EConversionReversibility::Irreversible};
    }

    ue::TResult<ue::information::Value> ConvertTruncatedDuration(const std::int64_t& milliseconds)
    {
        if (milliseconds < -1'000'000'000 || milliseconds > 1'000'000'000)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const std::int64_t wholeSeconds = milliseconds / 1000;

        return ue::information::Value::MakeCopyable<double>(static_cast<double>(wholeSeconds));
    }

    ue::TResult<ue::information::Value> ConvertExactSeconds(const double& seconds)
    {
        if (!(seconds >= -1'000'000.0 && seconds <= 1'000'000.0))
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const auto wholeSeconds = static_cast<std::int64_t>(seconds);

        if (static_cast<double>(wholeSeconds) != seconds)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return ue::information::Value::MakeCopyable<std::int64_t>(wholeSeconds * 1000);
    }

    ue::TResult<void> CheckWholeDuration(const ue::contract::SConditionContext& context)
    {
        const auto* argument = context.FindInput("milliseconds");
        const auto* value =
            argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<std::int64_t>();

        if (value == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (*value < -1'000'000'000 || *value > 1'000'000'000 || *value % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    ue::TResult<void> CheckExactDurationResult(const ue::contract::SConditionContext& context)
    {
        const auto* input = context.FindInput("milliseconds");
        const auto* output = context.FindOutput("seconds");

        const auto* milliseconds =
            input == nullptr ? nullptr : input->Value.NativeView().TryGet<std::int64_t>();

        const auto* seconds =
            output == nullptr ? nullptr : output->Value.NativeView().TryGet<double>();

        if (milliseconds == nullptr || seconds == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (*milliseconds % 1000 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        const std::int64_t wholeSeconds = *milliseconds / 1000;

        if (*seconds != static_cast<double>(wholeSeconds))
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    ue::TResult<ue::contract::SPropertyAssessment>
    AssessDurationProperty(const ue::contract::ContractDescriptor& descriptor,
                           const ue::contract::ContractProperty& property)
    {
        if (descriptor.Id().Text() == "example.duration_conversion" &&
            descriptor.Version().Major == 1 && descriptor.Version().Minor == 0 &&
            descriptor.Version().Patch == 0 &&
            property.Kind() == ue::contract::EContractPropertyKind::Guarantee &&
            property.Id().Text() == "example.success.exact_result")
        {
            // This consumer recognizes the requirement. It does not certify execution.
            return ue::contract::SPropertyAssessment{.Supported = true};
        }

        return ue::contract::SPropertyAssessment{};
    }

    struct SPositiveDurationContract
    {
        ue::contract::ContractView View;
        std::int64_t MaximumMilliseconds;

        ue::TResult<void> ValidateBefore(ue::contract::ArgumentSequenceView inputs) const
        {
            const auto validated = View.ValidateBefore(inputs, {.RequireContentValidation = true});

            if (!validated)
            {
                return validated;
            }

            const ue::contract::SConditionContext context{
                inputs, {}, ue::contract::EConditionStage::Before};

            const auto* argument = context.FindInput("duration");
            const auto* duration = argument == nullptr
                                       ? nullptr
                                       : argument->Value.NativeView().TryGet<SPositiveDuration>();

            if (duration == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            if (duration->Milliseconds > MaximumMilliseconds)
            {
                return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
            }

            return {};
        }
    };
} // namespace

int main()
{
    {
        auto channel = ue::execution::TWaitingMessageChannel<int>::Create(1);
        auto source = ue::execution::TWaitingEventSource<int>::Create(1, 1);
        if (!channel || !source)
        {
            return EXIT_FAILURE;
        }
        auto message = std::make_unique<int>(7);
        const auto subscription = (*source)->Subscribe();
        const auto event = std::make_shared<const int>(8);
        const ue::execution::OptionalDeadline expired{ue::execution::Deadline::min()};
        if (!subscription || !(*channel)->Send(message, {}, expired) || message)
        {
            return EXIT_FAILURE;
        }
        const auto received = (*channel)->Receive({}, expired);
        const auto published = (*source)->Publish(event, {}, expired);
        const auto observed = (*source)->Receive(*subscription, {}, expired);
        if (!received || **received != 7 || !published || *published != 1 || !observed ||
            observed->get() != event.get())
        {
            return EXIT_FAILURE;
        }
        const ue::execution::SInteractionObservation unknown{};
        if (unknown.Outcome != ue::execution::EObservedOutcome::Indeterminate ||
            unknown.Effects != ue::execution::EObservedEffects::Indeterminate)
        {
            return EXIT_FAILURE;
        }
    }

    {
        auto stream = ue::execution::WaitingByteStream::Create(1);
        if (!stream)
        {
            return EXIT_FAILURE;
        }
        const std::array input{std::byte{1}, std::byte{2}};
        const ue::execution::OptionalDeadline expired{ue::execution::Deadline::min()};
        const auto progress = (*stream)->WriteAll(input, {}, expired);
        const auto closed = (*stream)->Close();
        std::array output{std::byte{0}, std::byte{99}};
        const auto read = (*stream)->ReadAll(output, {}, expired);
        if (progress.Transferred != 1 || progress.Stop != ue::execution::ETransferStop::Expired ||
            progress.Error != std::errc::timed_out || !closed || !*closed ||
            read.Transferred != 1 || read.Stop != ue::execution::ETransferStop::EndOfStream ||
            output != std::array{std::byte{1}, std::byte{99}})
        {
            return EXIT_FAILURE;
        }
    }

    {
        auto stream = ue::execution::ByteStream::Create(2);
        if (!stream)
        {
            return EXIT_FAILURE;
        }
        const std::array input{std::byte{1}, std::byte{2}, std::byte{3}};
        std::array output{std::byte{0}, std::byte{0}, std::byte{99}};
        const auto written = (*stream)->TryWrite(input);
        const auto full = (*stream)->TryWrite(input);
        const auto closed = (*stream)->Close();
        const auto read = (*stream)->TryRead(output);
        const auto eof = (*stream)->TryRead(output);
        if (!written || *written != 2 || full || full.error() != std::errc::no_buffer_space ||
            !closed || !*closed || !read || *read != 2 || !eof || *eof != 0 ||
            output != std::array{std::byte{1}, std::byte{2}, std::byte{99}})
        {
            return EXIT_FAILURE;
        }
    }

    {
        auto source = ue::execution::TEventSource<int>::Create(2, 1);
        if (!source)
        {
            return EXIT_FAILURE;
        }
        const auto a = (*source)->Subscribe();
        const auto b = (*source)->Subscribe();
        const auto event = std::make_shared<const int>(73);
        if (!a || !b)
        {
            return EXIT_FAILURE;
        }
        const auto published = (*source)->TryPublish(event);
        const auto first = (*source)->TryReceive(*a);
        const auto rejected = (*source)->TryPublish(event);
        const auto retired = (*source)->Unsubscribe(*b);
        const auto closed = (*source)->Close();
        if (!published || *published != 2 || !first || first->get() != event.get() || rejected ||
            rejected.error() != std::errc::no_buffer_space || !retired || *retired != 1 ||
            !closed || !*closed)
        {
            return EXIT_FAILURE;
        }
    }

    {
        using ue::execution::TMessageChannel;
        auto channel = TMessageChannel<int>::Create(1);
        if (!channel)
        {
            return EXIT_FAILURE;
        }
        auto message = std::make_unique<int>(73);
        auto rejected = std::make_unique<int>(74);
        const auto* identity = message.get();
        if (!(*channel)->TrySend(message) || message)
        {
            return EXIT_FAILURE;
        }
        const auto full = (*channel)->TrySend(rejected);
        const auto closed = (*channel)->Close();
        const auto received = (*channel)->TryReceive();
        const auto drained = (*channel)->TryReceive();
        if (full || full.error() != std::errc::no_buffer_space || !rejected || *rejected != 74 ||
            !closed || !*closed || !received || received->get() != identity || **received != 73 ||
            drained || drained.error() != std::errc::broken_pipe)
        {
            return EXIT_FAILURE;
        }
    }

    {
        using namespace ue::execution;
        auto channel = TCompletionChannel<ue::TResult<int>>::Create();
        if (!channel)
        {
            return EXIT_FAILURE;
        }
        std::mutex mutex;
        std::condition_variable_any condition;
        bool published = false;
        auto worker = ExecutionWorker::Start(
            [producer = std::move(channel->Producer), &mutex, &condition,
             &published](std::stop_token token) mutable noexcept
            {
                std::unique_lock lock{mutex};
                const auto waited =
                    WaitForCondition(condition, lock, token, {}, []() noexcept { return false; });
                lock.unlock();
                auto outcome = !waited && waited.error() == std::errc::operation_canceled
                                   ? ue::TResult<int>{std::unexpected(waited.error())}
                                   : ue::TResult<int>{73};
                published = producer.Publish(std::move(outcome)).has_value();
            });
        if (!worker)
        {
            return EXIT_FAILURE;
        }
        const auto requested = worker->RequestStop();
        const auto joined = worker->Join();
        if (!joined)
        {
            return EXIT_FAILURE;
        }
        const auto outcome = channel->Observer.Consume();
        if (!requested || !*requested || !published || !outcome || *outcome ||
            outcome->error() != std::errc::operation_canceled)
        {
            return EXIT_FAILURE;
        }
    }

    {
        using namespace ue::execution;
        auto source = CancellationSource::Create();
        if (!source)
        {
            return EXIT_FAILURE;
        }

        CancellationAcknowledgement acknowledgement{source->GetToken()};
        const auto now = MonotonicClock::now();
        const auto deadline = MakeDeadline(now, MonotonicDuration::zero());
        const auto requested = source->RequestStop();
        if (!deadline || !IsExpired(*deadline, now) || !requested || !*requested ||
            !acknowledgement.IsStopRequested() || acknowledgement.IsAcknowledged())
        {
            return EXIT_FAILURE;
        }

        const auto acknowledged = acknowledgement.Acknowledge();
        if (!acknowledged || !*acknowledged || !acknowledgement.IsAcknowledged())
        {
            return EXIT_FAILURE;
        }
    }

    {
        using namespace ue::execution;
        auto source = CancellationSource::Create();
        auto channel = TCompletionChannel<ue::TResult<int>>::Create();
        if (!source || !channel)
        {
            return EXIT_FAILURE;
        }
        const auto token = source->GetToken();
        const auto timeout = channel->Observer.WaitFor(MonotonicDuration::zero());
        if (timeout || timeout.error() != std::errc::timed_out || token.stop_requested())
        {
            return EXIT_FAILURE;
        }
        const auto requested = source->RequestStop();
        if (!requested || !*requested)
        {
            return EXIT_FAILURE;
        }
        bool published = false;
        std::jthread worker{[producer = std::move(channel->Producer), token, &published]() mutable
                            {
                                auto owned = std::move(producer);
                                CancellationAcknowledgement acknowledgement{token};
                                const auto accepted = acknowledgement.Acknowledge();
                                auto outcome =
                                    accepted && *accepted
                                        ? ue::TResult<int>{std::unexpected(
                                              std::make_error_code(std::errc::operation_canceled))}
                                        : ue::TResult<int>{17};
                                published = owned.Publish(std::move(outcome)).has_value();
                            }};
        const auto limit = std::chrono::duration_cast<MonotonicDuration>(std::chrono::seconds{30});
        const auto waited = channel->Observer.WaitFor(limit);
        worker.join();
        const auto result = channel->Observer.Consume();
        if (!published || !waited || !result || *result ||
            result->error() != std::errc::operation_canceled)
        {
            return EXIT_FAILURE;
        }
    }

    {
        auto channel = ue::execution::TCompletionChannel<int>::Create();
        if (!channel)
        {
            return EXIT_FAILURE;
        }

        bool published = false;
        std::jthread worker{[producer = std::move(channel->Producer), &published]() mutable
                            { published = producer.Publish(73).has_value(); }};
        const auto result = channel->Observer.Consume();
        worker.join();
        if (!published || !result || *result != 73)
        {
            return EXIT_FAILURE;
        }
    }

    {
        auto channel = ue::execution::TCompletionChannel<int>::Create();
        if (!channel || !channel->Producer.Publish(42))
        {
            return EXIT_FAILURE;
        }

        const auto result = channel->Observer.Consume();
        if (!result || *result != 42)
        {
            return EXIT_FAILURE;
        }
    }

    {
        using ue::execution::EExecutionState;
        ue::execution::ExecutionLifecycle lifecycle;

        const auto refused = lifecycle.Start();
        if (refused || refused.error() != ue::make_error_code(ue::EErrorCode::InvalidState) ||
            lifecycle.State() != EExecutionState::Requested || !lifecycle.Accept() ||
            !lifecycle.MarkPending() || !lifecycle.Start() || !lifecycle.Terminate() ||
            !lifecycle.IsTerminal() || lifecycle.State() != EExecutionState::Terminated)
        {
            return EXIT_FAILURE;
        }
    }

    if (!sdk_example::RunExecutionInteraction())
    {
        return EXIT_FAILURE;
    }

    if (!sdk_example::RunDynamicFoundation("ue-sdk-fixture.txt",
                                           "ue-sdk-protected-second-fixture.txt"))
    {
        return EXIT_FAILURE;
    }

    const auto semanticType = ue::information::SemanticTypeId::Parse("ue.core.duration");

    const auto representation =
        ue::information::RepresentationId::Parse("ue.core.duration.milliseconds");

    if (!semanticType || !representation || semanticType->Text() != "ue.core.duration" ||
        representation->Text() != "ue.core.duration.milliseconds")
    {
        return EXIT_FAILURE;
    }

    const auto semanticDescriptor =
        ue::information::SemanticTypeDescriptor::Create(*semanticType, {1, 0, 0});

    if (!semanticDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto representationDescriptor = ue::information::RepresentationDescriptor::Create(
        *representation, {2, 0, 0}, *semanticDescriptor);

    if (!representationDescriptor || representationDescriptor->Id() != *representation ||
        representationDescriptor->SemanticId() != *semanticType ||
        representationDescriptor->Version().Major != 2 ||
        representationDescriptor->SemanticVersion().Major != 1)
    {
        return EXIT_FAILURE;
    }

    const auto nativeRepresentation =
        ue::information::NativeRepresentation::Create<std::int64_t>(*representationDescriptor);

    if (!nativeRepresentation)
    {
        return EXIT_FAILURE;
    }

    const auto directComparison =
        ue::information::CompareRepresentations(*nativeRepresentation, *nativeRepresentation);

    if (!directComparison || !directComparison->HasMatchingMetadata() ||
        directComparison->DirectCompatibility != ue::information::ECompatibility::Compatible)
    {
        return EXIT_FAILURE;
    }

    const auto independentRepresentation = *nativeRepresentation;

    const auto independentComparison =
        ue::information::CompareRepresentations(*nativeRepresentation, independentRepresentation);

    if (!independentComparison || independentComparison->SameAssociation ||
        !independentComparison->HasMatchingMetadata() ||
        independentComparison->NativeCompatibility != ue::information::ECompatibility::Compatible ||
        independentComparison->DirectCompatibility != ue::information::ECompatibility::Undetermined)
    {
        return EXIT_FAILURE;
    }

    const auto secondsId = ue::information::RepresentationId::Parse("ue.core.duration.seconds");

    const auto durationConversionId =
        ue::information::ConversionId::Parse("example.milliseconds_to_seconds");

    if (!secondsId || !durationConversionId)
    {
        return EXIT_FAILURE;
    }

    const auto secondsDescriptor = ue::information::RepresentationDescriptor::Create(
        *secondsId, {1, 0, 0}, *semanticDescriptor);

    if (!secondsDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto secondsAssociation =
        ue::information::NativeRepresentation::Create<double>(*secondsDescriptor);

    if (!secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto durationContractId =
        ue::information::ContractId::Parse("example.duration_conversion");

    if (!durationContractId)
    {
        return EXIT_FAILURE;
    }

    const auto durationContract =
        ue::contract::ContractDescriptor::Create(*durationContractId, {1, 0, 0});

    if (!durationContract)
    {
        return EXIT_FAILURE;
    }

    const auto millisecondsRequirement = ue::contract::InformationRequirement::Create(
        "milliseconds", *nativeRepresentation, ue::contract::EInformationPresence::Required);

    const auto secondsRequirement = ue::contract::InformationRequirement::Create(
        "seconds", *secondsAssociation, ue::contract::EInformationPresence::Required);

    if (!millisecondsRequirement || !secondsRequirement)
    {
        return EXIT_FAILURE;
    }

    const auto durationSignature = ue::contract::ContractSignature::Create(
        *durationContract, {*millisecondsRequirement}, {*secondsRequirement});

    if (!durationSignature || durationSignature->Inputs().size() != 1 ||
        durationSignature->Outputs().size() != 1)
    {
        return EXIT_FAILURE;
    }

    const auto* durationInput = durationSignature->FindInput("milliseconds");

    const auto* durationOutput = durationSignature->FindOutput("seconds");

    if (durationInput == nullptr || durationOutput == nullptr || !durationInput->IsRequired() ||
        !durationOutput->IsRequired() ||
        durationInput->Representation() != &*nativeRepresentation ||
        durationOutput->Representation() != &*secondsAssociation ||
        durationSignature->FindInput("seconds") != nullptr ||
        durationSignature->FindOutput("milliseconds") != nullptr ||
        durationSignature->Descriptor().Id() != *durationContractId)
    {
        return EXIT_FAILURE;
    }

    const auto duplicateDurationSignature = ue::contract::ContractSignature::Create(
        *durationContract, {*millisecondsRequirement, *millisecondsRequirement},
        {*secondsRequirement});

    if (duplicateDurationSignature ||
        duplicateDurationSignature.error() != std::make_error_code(std::errc::invalid_argument))
    {
        return EXIT_FAILURE;
    }

    const auto durationConversion = ue::information::ConversionDescriptor::Create(
        *durationConversionId, {1, 0, 0}, *nativeRepresentation, *secondsAssociation,
        {ue::information::EConversionPreservation::Conditional,
         ue::information::EConversionReversibility::Conditional});

    if (!durationConversion ||
        !durationConversion->MatchesEndpoints(*nativeRepresentation, *secondsAssociation) ||
        durationConversion->MatchesEndpoints(*secondsAssociation, *nativeRepresentation) ||
        durationConversion->Guarantees().Preservation !=
            ue::information::EConversionPreservation::Conditional)
    {
        return EXIT_FAILURE;
    }

    const std::int64_t milliseconds = 5000;
    const double seconds = 5.0;

    if (!nativeRepresentation->Matches(ue::information::ValueView::Borrow(milliseconds)) ||
        nativeRepresentation->Matches(ue::information::ValueView::Borrow(seconds)))
    {
        return EXIT_FAILURE;
    }

    const auto semanticView = ue::information::SemanticValueView::Bind(
        *nativeRepresentation, ue::information::ValueView::Borrow(milliseconds));

    if (!semanticView || semanticView->Association() != &*nativeRepresentation ||
        semanticView->NativeView().TryGet<std::int64_t>() != &milliseconds)
    {
        return EXIT_FAILURE;
    }

    const std::array durationArguments{ue::contract::SNamedArgument{"milliseconds", *semanticView}};

    const std::array unknownDurationArguments{
        ue::contract::SNamedArgument{"unknown", *semanticView}};

    const std::array duplicateDurationArguments{durationArguments[0], durationArguments[0]};

    if (!ue::contract::CheckInputs(*durationSignature, durationArguments) ||
        !ue::contract::ValidateInputs(*durationSignature, durationArguments) ||
        ue::contract::CheckInputs(*durationSignature, {}) ||
        ue::contract::CheckInputs(*durationSignature, unknownDurationArguments) ||
        ue::contract::CheckInputs(*durationSignature, duplicateDurationArguments))
    {
        return EXIT_FAILURE;
    }

    const auto missingDurationValidator = ue::contract::ValidateInputs(
        *durationSignature, durationArguments, {.RequireContentValidation = true});

    if (missingDurationValidator || missingDurationValidator.error() !=
                                        std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto wholeDurationCondition = ue::contract::ContractCondition::Create(
        "whole_seconds", ue::contract::EConditionPhase::Precondition, CheckWholeDuration);

    const auto exactDurationCondition = ue::contract::ContractCondition::Create(
        "exact_result", ue::contract::EConditionPhase::Postcondition, CheckExactDurationResult);

    if (!wholeDurationCondition || !exactDurationCondition)
    {
        return EXIT_FAILURE;
    }

    const auto durationConditions = ue::contract::ContractConditions::Create(
        *durationSignature, {*wholeDurationCondition, *exactDurationCondition});

    if (!durationConditions || !durationConditions->ValidateBefore(durationArguments))
    {
        return EXIT_FAILURE;
    }

    const auto exactResultId =
        ue::information::ContractPropertyId::Parse("example.success.exact_result");

    if (!exactResultId)
    {
        return EXIT_FAILURE;
    }

    const auto exactResultProperty = ue::contract::ContractProperty::Create(
        *exactResultId, ue::contract::EContractPropertyKind::Guarantee,
        ue::contract::EPropertyRequirement::RequireSupport);

    const auto enforcementProperty = ue::contract::ContractProperty::Create(
        *exactResultId, ue::contract::EContractPropertyKind::Guarantee,
        ue::contract::EPropertyRequirement::RequireEnforcement);

    if (!exactResultProperty || !enforcementProperty)
    {
        return EXIT_FAILURE;
    }

    const auto durationDeclarations = ue::contract::ContractDeclarations::Create(
        durationSignature->Descriptor(), {*exactResultProperty});

    const auto mandatoryEnforcement = ue::contract::ContractDeclarations::Create(
        durationSignature->Descriptor(), {*enforcementProperty});

    if (!durationDeclarations || !mandatoryEnforcement ||
        durationDeclarations->Coverage().Effects !=
            ue::contract::EDeclarationCoverage::Unspecified ||
        durationDeclarations->Coverage().Authority !=
            ue::contract::EDeclarationCoverage::Unspecified ||
        !durationDeclarations->CheckMandatoryProperties(AssessDurationProperty))
    {
        return EXIT_FAILURE;
    }

    const auto rejectedEnforcement =
        mandatoryEnforcement->CheckMandatoryProperties(AssessDurationProperty);

    if (rejectedEnforcement ||
        rejectedEnforcement.error() != std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto durationContractView = ue::contract::ContractView::Create(
        *durationSignature, {.Conditions = std::cref(*durationConditions),
                             .Declarations = std::cref(*durationDeclarations)});

    const auto enforcedContractView = ue::contract::ContractView::Create(
        *durationSignature, {.Conditions = std::cref(*durationConditions),
                             .Declarations = std::cref(*mandatoryEnforcement)});

    if (!durationContractView || !enforcedContractView ||
        !durationContractView->CheckMandatoryProperties(AssessDurationProperty) ||
        !durationContractView->ValidateBefore(durationArguments))
    {
        return EXIT_FAILURE;
    }

    const auto rejectedView =
        enforcedContractView->CheckMandatoryProperties(AssessDurationProperty);

    if (rejectedView ||
        rejectedView.error() != std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto exactConversionId =
        ue::information::ConversionId::Parse("example.exact_milliseconds_to_seconds");

    if (!exactConversionId)
    {
        return EXIT_FAILURE;
    }

    const auto exactConversionDescriptor = ue::information::ConversionDescriptor::Create(
        *exactConversionId, {1, 0, 0}, *nativeRepresentation, *secondsAssociation,
        {ue::information::EConversionPreservation::Lossless,
         ue::information::EConversionReversibility::Reversible});

    if (!exactConversionDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto exactConverter =
        ue::information::NativeConversion::Create<std::int64_t, double, ConvertExactDuration>(
            *exactConversionDescriptor);

    if (!exactConverter)
    {
        return EXIT_FAILURE;
    }

    const auto convertedDuration = exactConverter->Convert(*semanticView);

    if (!convertedDuration || convertedDuration->Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* convertedSeconds = convertedDuration->AsReadOnly().NativeView().TryGet<double>();

    if (convertedSeconds == nullptr || *convertedSeconds != seconds)
    {
        return EXIT_FAILURE;
    }

    const std::array durationOutputs{
        ue::contract::SNamedArgument{"seconds", convertedDuration->AsReadOnly()}};

    const std::array incompatibleDurationOutputs{
        ue::contract::SNamedArgument{"seconds", *semanticView}};

    if (!ue::contract::CheckOutputs(*durationSignature, durationOutputs) ||
        !ue::contract::ValidateOutputs(*durationSignature, durationOutputs) ||
        ue::contract::ValidateOutputs(*durationSignature, incompatibleDurationOutputs))
    {
        return EXIT_FAILURE;
    }

    if (!durationConditions->ValidateAfter(durationArguments, durationOutputs))
    {
        return EXIT_FAILURE;
    }

    const double incorrectSeconds = 6.0;
    const auto incorrectSecondsView = ue::information::SemanticValueView::Bind(
        *secondsAssociation, ue::information::ValueView::Borrow(incorrectSeconds));

    if (!incorrectSecondsView)
    {
        return EXIT_FAILURE;
    }

    const std::array incorrectDurationOutputs{
        ue::contract::SNamedArgument{"seconds", *incorrectSecondsView}};

    const auto rejectedPostcondition =
        durationConditions->ValidateAfter(durationArguments, incorrectDurationOutputs);

    if (rejectedPostcondition ||
        rejectedPostcondition.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    if (!durationContractView->ValidateAfter(durationArguments, durationOutputs) ||
        durationContractView->ValidateAfter(durationArguments, incorrectDurationOutputs))
    {
        return EXIT_FAILURE;
    }

    const std::int64_t fractionalDuration = 1750;

    const auto fractionalView = ue::information::SemanticValueView::Bind(
        *nativeRepresentation, ue::information::ValueView::Borrow(fractionalDuration));

    if (!fractionalView)
    {
        return EXIT_FAILURE;
    }

    const std::array fractionalArguments{
        ue::contract::SNamedArgument{"milliseconds", *fractionalView}};

    const auto rejectedPrecondition = durationConditions->ValidateBefore(fractionalArguments);

    if (rejectedPrecondition ||
        rejectedPrecondition.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    const auto rejectedDuration = exactConverter->Convert(*fractionalView);

    if (rejectedDuration ||
        rejectedDuration.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    const auto conditionalConverter = ue::information::NativeConversion::CreateAssessed<
        std::int64_t, double, ConvertTruncatedDuration, AssessDuration>(*durationConversion);

    if (!conditionalConverter || !conditionalConverter->CanAssess())
    {
        return EXIT_FAILURE;
    }

    const auto conditionalExact = conditionalConverter->Convert(*semanticView);

    if (!conditionalExact || conditionalExact->Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* exactSeconds = conditionalExact->AsReadOnly().NativeView().TryGet<double>();

    if (exactSeconds == nullptr || *exactSeconds != 5.0)
    {
        return EXIT_FAILURE;
    }

    const auto conditionalRejected = conditionalConverter->Convert(*fractionalView);

    if (conditionalRejected ||
        conditionalRejected.error() != std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto acceptedLoss = conditionalConverter->Convert(
        *fractionalView, ue::information::SConversionPolicy{.AllowLossy = true});

    if (!acceptedLoss || acceptedLoss->Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* truncatedSeconds = acceptedLoss->AsReadOnly().NativeView().TryGet<double>();

    if (truncatedSeconds == nullptr || *truncatedSeconds != 1.0)
    {
        return EXIT_FAILURE;
    }

    const auto rejectedReversibility = conditionalConverter->Convert(
        *fractionalView,
        ue::information::SConversionPolicy{.AllowLossy = true, .RequireReversible = true});

    if (rejectedReversibility ||
        rejectedReversibility.error() != std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto reverseConversionId =
        ue::information::ConversionId::Parse("example.exact_seconds_to_milliseconds");

    if (!reverseConversionId)
    {
        return EXIT_FAILURE;
    }

    const auto reverseDescriptor = ue::information::ConversionDescriptor::Create(
        *reverseConversionId, {1, 0, 0}, *secondsAssociation, *nativeRepresentation,
        {ue::information::EConversionPreservation::Lossless,
         ue::information::EConversionReversibility::Reversible});

    if (!reverseDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto reverseConverter =
        ue::information::NativeConversion::Create<double, std::int64_t, ConvertExactSeconds>(
            *reverseDescriptor);

    if (!reverseConverter)
    {
        return EXIT_FAILURE;
    }

    const std::array roundTripPath{std::cref(*exactConverter), std::cref(*reverseConverter)};

    constexpr ue::information::SConversionPolicy RoundTripPolicy{.RequireReversible = true};

    const auto pathAssessment = ue::information::AssessConversionPath(
        *nativeRepresentation, *nativeRepresentation, roundTripPath, RoundTripPolicy);

    if (!pathAssessment || *pathAssessment != ue::information::ECompatibility::Adaptable)
    {
        return EXIT_FAILURE;
    }

    const auto roundTrip = ue::information::ConvertChain(*semanticView, *nativeRepresentation,
                                                         roundTripPath, RoundTripPolicy);

    if (!roundTrip || roundTrip->Association() != &*nativeRepresentation)
    {
        return EXIT_FAILURE;
    }

    const auto* roundTripMilliseconds = roundTrip->AsReadOnly().NativeView().TryGet<std::int64_t>();

    if (roundTripMilliseconds == nullptr || *roundTripMilliseconds != milliseconds ||
        roundTripMilliseconds == &milliseconds)
    {
        return EXIT_FAILURE;
    }

    const auto semanticOwner = ue::information::SemanticValue::Bind(
        *nativeRepresentation, ue::information::Value::MakeCopyable<std::int64_t>(5000));

    if (!semanticOwner || !semanticOwner->CanClone())
    {
        return EXIT_FAILURE;
    }

    const auto semanticClone = semanticOwner->Clone();

    if (!semanticClone || semanticClone->Association() != semanticOwner->Association())
    {
        return EXIT_FAILURE;
    }

    const auto* semanticNumber = semanticOwner->AsReadOnly().NativeView().TryGet<std::int64_t>();

    const auto* clonedSemanticNumber =
        semanticClone->AsReadOnly().NativeView().TryGet<std::int64_t>();

    if (semanticNumber == nullptr || clonedSemanticNumber == nullptr ||
        semanticNumber == clonedSemanticNumber || *semanticNumber != 5000 ||
        *clonedSemanticNumber != 5000)
    {
        return EXIT_FAILURE;
    }

    const auto customSemanticId =
        ue::information::SemanticTypeId::Parse("example.nonnegative_duration");

    const auto customRepresentationId =
        ue::information::RepresentationId::Parse("example.nonnegative_milliseconds");

    if (!customSemanticId || !customRepresentationId)
    {
        return EXIT_FAILURE;
    }

    const auto customType =
        ue::information::SemanticTypeDescriptor::Create(*customSemanticId, {1, 0, 0});

    if (!customType)
    {
        return EXIT_FAILURE;
    }

    const auto customDescriptor = ue::information::RepresentationDescriptor::Create(
        *customRepresentationId, {1, 0, 0}, *customType);

    if (!customDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto customAssociation = ue::information::NativeRepresentation::CreateValidated<
        SPositiveDuration, ValidatePositiveDuration>(*customDescriptor);

    if (!customAssociation || !customAssociation->CanValidate())
    {
        return EXIT_FAILURE;
    }

    SPositiveDuration customDuration{5000};

    const auto customValue = ue::information::SemanticValueView::Bind(
        *customAssociation, ue::information::ValueView::Borrow(customDuration));

    if (!customValue || !customValue->Validate())
    {
        return EXIT_FAILURE;
    }

    customDuration.Milliseconds = -1;

    const auto invalidDuration = customValue->Validate();

    if (invalidDuration ||
        invalidDuration.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    const auto customContractId = ue::information::ContractId::Parse("example.limited_duration");

    if (!customContractId)
    {
        return EXIT_FAILURE;
    }

    const auto customContractDescriptor =
        ue::contract::ContractDescriptor::Create(*customContractId, {1, 0, 0});

    const auto customRequirement = ue::contract::InformationRequirement::Create(
        "duration", *customAssociation, ue::contract::EInformationPresence::Required);

    if (!customContractDescriptor || !customRequirement)
    {
        return EXIT_FAILURE;
    }

    const auto customSignature = ue::contract::ContractSignature::Create(*customContractDescriptor,
                                                                         {*customRequirement}, {});

    if (!customSignature)
    {
        return EXIT_FAILURE;
    }

    const auto customContractView = ue::contract::ContractView::Create(*customSignature);

    if (!customContractView)
    {
        return EXIT_FAILURE;
    }

    const SPositiveDurationContract narrowDuration{*customContractView, 5000};
    const SPositiveDurationContract wideDuration{*customContractView, 10000};

    const std::array customArguments{ue::contract::SNamedArgument{"duration", *customValue}};

    customDuration.Milliseconds = 5000;

    if (!narrowDuration.ValidateBefore(customArguments))
    {
        return EXIT_FAILURE;
    }

    customDuration.Milliseconds = 6000;

    const auto narrowRejection = narrowDuration.ValidateBefore(customArguments);

    if (narrowRejection ||
        narrowRejection.error() != std::make_error_code(std::errc::result_out_of_range) ||
        !wideDuration.ValidateBefore(customArguments))
    {
        return EXIT_FAILURE;
    }

    customDuration.Milliseconds = -1;

    const auto negativeRejection = wideDuration.ValidateBefore(customArguments);

    if (negativeRejection ||
        negativeRejection.error() != std::make_error_code(std::errc::result_out_of_range))
    {
        return EXIT_FAILURE;
    }

    const auto durationContributionId =
        ue::information::ContributionId::Parse("example.duration.native");

    const auto durationContributionKind =
        ue::information::ContributionKindId::Parse("example.behavior");

    const auto durationExtensionId =
        ue::information::ExtensionId::Parse("example.duration_extension");

    if (!durationContributionId || !durationContributionKind || !durationExtensionId)
    {
        return EXIT_FAILURE;
    }

    const auto directContribution = ue::contributions::ContributionDescriptor::Create(
        *durationContributionId, {1, 0, 0}, *durationContributionKind);

    const auto extensionContribution = ue::contributions::ContributionDescriptor::Create(
        *durationContributionId, {2, 0, 0}, *durationContributionKind,
        std::optional{*durationExtensionId});

    if (!directContribution || !extensionContribution || !directContribution->HasValue() ||
        !extensionContribution->HasValue() || directContribution->Origin() ||
        !extensionContribution->Origin() ||
        *extensionContribution->Origin() != *durationExtensionId ||
        directContribution->Id() != extensionContribution->Id() ||
        directContribution->Kind() != *durationContributionKind ||
        extensionContribution->Kind() != *durationContributionKind ||
        directContribution->Version().Major != 1 || extensionContribution->Version().Major != 2)
    {
        return EXIT_FAILURE;
    }

    const auto directContributionView =
        ue::contributions::ContributionView::Create(*directContribution, *durationContractView);

    const auto extensionContributionView =
        ue::contributions::ContributionView::Create(*extensionContribution, *durationContractView);

    const auto metadataOnlyContribution =
        ue::contributions::ContributionView::Create(*directContribution);

    if (!directContributionView || !extensionContributionView || !metadataOnlyContribution ||
        !directContributionView->CheckAssociations() ||
        !extensionContributionView->CheckAssociations() ||
        &directContributionView->Descriptor() != &*directContribution ||
        &extensionContributionView->Descriptor() != &*extensionContribution ||
        !directContributionView->Contract() || !extensionContributionView->Contract() ||
        &directContributionView->Contract()->Signature() != &*durationSignature ||
        &extensionContributionView->Contract()->Signature() != &*durationSignature ||
        metadataOnlyContribution->Contract())
    {
        return EXIT_FAILURE;
    }

    ue::contributions::ContributionCatalog catalog;

    if (!catalog.Register(*directContributionView) || !catalog.Register(*extensionContributionView))
    {
        return EXIT_FAILURE;
    }

    const auto duplicate = catalog.Register(*metadataOnlyContribution);
    const auto found = catalog.Find(directContribution->Id(), {1, 0, 0});

    if (duplicate || duplicate.error() != ue::make_error_code(ue::EErrorCode::AlreadyExists) ||
        !found || !found->Contribution.Contract() ||
        &found->Contribution.Descriptor() != &*directContribution || catalog.Entries().size() != 2)
    {
        return EXIT_FAILURE;
    }

    if (!catalog.Remove(directContribution->Id(), {1, 0, 0}) || catalog.Entries().size() != 1 ||
        &catalog.Entries().front().Contribution.Descriptor() != &*extensionContribution ||
        !found->Contribution.CheckAssociations())
    {
        return EXIT_FAILURE;
    }

    const auto missing = catalog.Find(directContribution->Id(), {1, 0, 0});

    if (missing || missing.error() != ue::make_error_code(ue::EErrorCode::NotFound))
    {
        return EXIT_FAILURE;
    }

    if (!catalog.Register(*directContributionView) ||
        !catalog.SetAvailability(extensionContribution->Id(), {2, 0, 0},
                                 ue::contributions::EContributionAvailability::Available) ||
        !catalog.SetAvailability(directContribution->Id(), {1, 0, 0},
                                 ue::contributions::EContributionAvailability::Unavailable))
    {
        return EXIT_FAILURE;
    }

    const auto discovered =
        catalog.Discover({.ContractIdentity = std::cref(durationSignature->Descriptor().Id()),
                          .Availability = ue::contributions::EContributionAvailability::Available});

    if (!discovered || discovered->size() != 1 ||
        &discovered->front().Contribution.Descriptor() != &*extensionContribution ||
        catalog.Entries().size() != 2)
    {
        return EXIT_FAILURE;
    }

    struct SCacheContribution
    {
        ue::contributions::ContributionDescriptor Descriptor;
        std::size_t MaximumEntries;
    };

    const SCacheContribution customCache{
        ue::contributions::ContributionDescriptor::Create(
            ue::information::ContributionId::Parse("example.cache.local").value(), {1, 0, 0},
            ue::information::ContributionKindId::Parse("example.cache_policy").value())
            .value(),
        256};

    const auto customView = ue::contributions::ContributionView::Create(customCache.Descriptor);

    ue::contributions::ContributionCatalog customCatalog;

    if (!customView || !customCatalog.Register(*customView) ||
        !customCatalog.Register(*directContributionView,
                                ue::contributions::EContributionAvailability::Available) ||
        !customCatalog.Register(*extensionContributionView,
                                ue::contributions::EContributionAvailability::Available))
    {
        return EXIT_FAILURE;
    }

    const auto customMatches =
        customCatalog.Discover({.Kind = std::cref(customCache.Descriptor.Kind())});

    const auto contractMatches = customCatalog.Discover(
        {.ContractIdentity = std::cref(durationSignature->Descriptor().Id()),
         .Availability = ue::contributions::EContributionAvailability::Available});

    if (!customMatches || customMatches->size() != 1 ||
        &customMatches->front().Contribution.Descriptor() != &customCache.Descriptor ||
        customMatches->front().Contribution.Contract() || customCache.MaximumEntries != 256 ||
        !contractMatches || contractMatches->size() != 2 ||
        &(*contractMatches)[0].Contribution.Descriptor() != &*directContribution ||
        &(*contractMatches)[1].Contribution.Descriptor() != &*extensionContribution)
    {
        return EXIT_FAILURE;
    }

    const auto exactContractComparison =
        ue::contract::CompareContracts(*durationContractView, *durationContractView);

    const auto independentSignature = *durationSignature;
    const auto independentContractView = ue::contract::ContractView::Create(independentSignature);

    if (!exactContractComparison || !independentContractView ||
        !exactContractComparison->HasMatchingAssociations() ||
        exactContractComparison->DirectCompatibility != ue::information::ECompatibility::Compatible)
    {
        return EXIT_FAILURE;
    }

    const auto independentContractComparison =
        ue::contract::CompareContracts(*durationContractView, *independentContractView);

    const auto differentGuarantees =
        ue::contract::CompareContracts(*durationContractView, *enforcedContractView);

    if (!independentContractComparison || !differentGuarantees ||
        !independentContractComparison->HasMatchingMetadata() ||
        independentContractComparison->SameSignature ||
        independentContractComparison->DirectCompatibility !=
            ue::information::ECompatibility::Undetermined ||
        differentGuarantees->SameDeclarations ||
        differentGuarantees->DirectCompatibility != ue::information::ECompatibility::Undetermined)
    {
        return EXIT_FAILURE;
    }

    const ue::contributions::SResolutionRequirements explicitResolutionRequirements{
        *durationContractView,
        {},
        [](const ue::contributions::SContributionRegistration&,
           const ue::contract::ContractDescriptor& descriptor,
           const ue::contract::ContractProperty& property)
        { return AssessDurationProperty(descriptor, property); }};

    const auto resolvedDurationContribution =
        ue::contributions::ResolveExplicit(customCatalog.Entries(), extensionContribution->Id(),
                                           {2, 0, 0}, explicitResolutionRequirements);

    const auto unavailableDurationContribution = ue::contributions::ResolveExplicit(
        catalog.Entries(), directContribution->Id(), {1, 0, 0}, explicitResolutionRequirements);

    const auto unassessedDurationContribution = ue::contributions::ResolveExplicit(
        customCatalog.Entries(), extensionContribution->Id(), {2, 0, 0}, {*durationContractView});

    if (!resolvedDurationContribution ||
        &resolvedDurationContribution->Contribution.Descriptor() != &*extensionContribution ||
        unavailableDurationContribution ||
        unavailableDurationContribution.error() !=
            std::make_error_code(std::errc::operation_not_supported) ||
        unassessedDurationContribution ||
        unassessedDurationContribution.error() !=
            std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto automaticDurationContribution =
        ue::contributions::ResolveAutomatic(catalog.Entries(), explicitResolutionRequirements);

    const auto ambiguousDurationContributions = ue::contributions::ResolveAutomatic(
        customCatalog.Entries(), explicitResolutionRequirements);

    const auto preferredDurationContribution = ue::contributions::ResolveAutomatic(
        customCatalog.Entries(), explicitResolutionRequirements,
        [](const ue::contributions::SContributionRegistration& first,
           const ue::contributions::SContributionRegistration& second)
            -> ue::TResult<std::weak_ordering>
        {
            return std::weak_ordering{first.Contribution.Descriptor().Version().Major <=>
                                      second.Contribution.Descriptor().Version().Major};
        });

    if (!automaticDurationContribution || !preferredDurationContribution ||
        ambiguousDurationContributions ||
        ambiguousDurationContributions.error() != ue::make_error_code(ue::EErrorCode::Ambiguous) ||
        &automaticDurationContribution->Contribution.Descriptor() != &*extensionContribution ||
        &preferredDurationContribution->Contribution.Descriptor() != &*extensionContribution)
    {
        return EXIT_FAILURE;
    }

    const auto directDurationBinding = ue::contributions::ContributionBinding::Create(
        *durationContractView, *directContributionView);
    const auto selectedDurationBinding = ue::contributions::ContributionBinding::Create(
        *durationContractView, preferredDurationContribution->Contribution);
    const auto mismatchedDurationBinding = ue::contributions::ContributionBinding::Create(
        *enforcedContractView, preferredDurationContribution->Contribution);

    if (!directDurationBinding || !selectedDurationBinding ||
        !directDurationBinding->CheckAssociations() ||
        !selectedDurationBinding->CheckAssociations() ||
        &selectedDurationBinding->RequestedContract().Signature() != &*durationSignature ||
        &selectedDurationBinding->Contribution().Descriptor() != &*extensionContribution ||
        mismatchedDurationBinding ||
        mismatchedDurationBinding.error() !=
            std::make_error_code(std::errc::operation_not_supported))
    {
        return EXIT_FAILURE;
    }

    const auto admissionDeclarations = ue::contract::ContractDeclarations::Create(
        durationSignature->Descriptor(), {},
        {.Effects = ue::contract::EDeclarationCoverage::Complete,
         .Authority = ue::contract::EDeclarationCoverage::Complete});

    if (!admissionDeclarations)
    {
        return EXIT_FAILURE;
    }

    const auto admissionContract = ue::contract::ContractView::Create(
        *durationSignature, {.Conditions = std::cref(*durationConditions),
                             .Declarations = std::cref(*admissionDeclarations)});
    const auto admissionDescriptor = ue::contributions::ContributionDescriptor::Create(
        ue::information::ContributionId::Parse("example.admission.native").value(), {1, 0, 0},
        ue::information::ContributionKindId::Parse("example.native").value());

    if (!admissionContract || !admissionDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto admissionContribution =
        ue::contributions::ContributionView::Create(*admissionDescriptor, *admissionContract);

    if (!admissionContribution)
    {
        return EXIT_FAILURE;
    }

    const auto admissionBinding =
        ue::contributions::ContributionBinding::Create(*admissionContract, *admissionContribution);
    const int admissionState = 7;
    const auto admissionEndpoint = ue::invocation::InvocationEndpoint::Create(
        *admissionContribution,
        [](ue::information::ValueView, ue::contract::ArgumentSequenceView,
           ue::invocation::InvocationOutputWriter&) -> ue::TResult<void>
        { return std::unexpected(std::make_error_code(std::errc::operation_not_supported)); },
        ue::information::ValueView::Borrow(admissionState));

    if (!admissionBinding || !admissionEndpoint ||
        ue::invocation::CheckInvocationAdmission(*admissionBinding, *admissionEndpoint,
                                                 durationArguments) ||
        !ue::invocation::CheckInvocationAdmission(
            *admissionBinding, *admissionEndpoint, durationArguments,
            [](const ue::contributions::ContributionBinding& binding,
               const ue::invocation::InvocationEndpoint& endpoint,
               ue::contract::ArgumentSequenceView,
               ue::contract::SArgumentValidationPolicy) -> ue::TResult<void>
            {
                const auto* state = endpoint.State().TryGet<int>();

                if (state == nullptr || *state != 7 ||
                    &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor())
                {
                    return std::unexpected(std::make_error_code(std::errc::permission_denied));
                }

                return {};
            }))
    {
        return EXIT_FAILURE;
    }

    ue::invocation::InvocationOutputBuilder durationOutputBuilder{*durationSignature};
    auto ownedSeconds = ue::information::SemanticValue::Bind(
        *secondsAssociation, ue::information::Value::Make<double>(seconds));

    if (!ownedSeconds || !durationOutputBuilder.Writer().Add("seconds", std::move(*ownedSeconds)))
    {
        return EXIT_FAILURE;
    }

    const auto ownedDurationOutputs = durationOutputBuilder.Finish();

    if (!ownedDurationOutputs || ownedDurationOutputs->Arguments().size() != 1 ||
        !admissionContract->ValidateAfter(durationArguments, ownedDurationOutputs->Arguments()))
    {
        return EXIT_FAILURE;
    }

    const auto* ownedDurationOutput = ownedDurationOutputs->Find("seconds");

    if (ownedDurationOutput == nullptr || ownedSeconds->HasValue() ||
        ownedDurationOutput->Value.Association() != &*secondsAssociation)
    {
        return EXIT_FAILURE;
    }

    const auto* ownedDurationSeconds = ownedDurationOutput->Value.NativeView().TryGet<double>();

    if (ownedDurationSeconds == nullptr || *ownedDurationSeconds != seconds)
    {
        return EXIT_FAILURE;
    }

    ue::invocation::InvocationOutputBuilder missingDurationOutputs{*durationSignature};

    const auto missingDurationResult = missingDurationOutputs.Finish();

    if (missingDurationResult ||
        missingDurationResult.error() != std::make_error_code(std::errc::invalid_argument))
    {
        return EXIT_FAILURE;
    }

    const auto executableDurationEndpoint = ue::invocation::InvocationEndpoint::Create(
        *admissionContribution,
        [](ue::information::ValueView state, ue::contract::ArgumentSequenceView inputs,
           ue::invocation::InvocationOutputWriter& writer) -> ue::TResult<void>
        {
            const auto* converter = state.TryGet<ue::information::NativeConversion>();

            if (converter == nullptr || inputs.size() != 1)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            auto converted = converter->Convert(inputs.front().Value);

            if (!converted)
            {
                return std::unexpected(converted.error());
            }

            return writer.Add("seconds", std::move(*converted));
        },
        ue::information::ValueView::Borrow(*exactConverter));

    if (!executableDurationEndpoint)
    {
        return EXIT_FAILURE;
    }

    const auto refusedDurationInvocation =
        ue::invocation::Invoke(*admissionBinding, *executableDurationEndpoint, durationArguments);

    if (refusedDurationInvocation ||
        refusedDurationInvocation.error().Phase != ue::invocation::EInvocationPhase::Admission ||
        refusedDurationInvocation.error().Error !=
            std::make_error_code(std::errc::permission_denied) ||
        refusedDurationInvocation.error().BehaviorCalled())
    {
        return EXIT_FAILURE;
    }

    const auto invokedDuration = ue::invocation::Invoke(
        *admissionBinding, *executableDurationEndpoint, durationArguments,
        {.Admit = [](const ue::contributions::ContributionBinding& binding,
                     const ue::invocation::InvocationEndpoint& endpoint,
                     ue::contract::ArgumentSequenceView inputs,
                     ue::contract::SArgumentValidationPolicy) -> ue::TResult<void>
         {
             if (endpoint.State().TryGet<ue::information::NativeConversion>() == nullptr ||
                 &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor() ||
                 inputs.size() != 1 || inputs.front().Name != "milliseconds")
             {
                 return std::unexpected(std::make_error_code(std::errc::permission_denied));
             }

             return {};
         }});

    if (!invokedDuration || invokedDuration->Arguments().size() != 1)
    {
        return EXIT_FAILURE;
    }

    const auto* invokedDurationOutput = invokedDuration->Find("seconds");
    const auto* invokedSeconds = invokedDurationOutput == nullptr
                                     ? nullptr
                                     : invokedDurationOutput->Value.NativeView().TryGet<double>();

    if (invokedSeconds == nullptr || *invokedSeconds != seconds)
    {
        return EXIT_FAILURE;
    }

    ue::contributions::ContributionCatalog invocationCatalog;

    if (!invocationCatalog.Register(*admissionContribution,
                                    ue::contributions::EContributionAvailability::Available))
    {
        return EXIT_FAILURE;
    }

    const ue::contributions::SResolutionRequirements invocationRequirements{.Contract =
                                                                                *admissionContract};
    const auto resolvedInvocation =
        ue::contributions::ResolveAutomatic(invocationCatalog.Entries(), invocationRequirements);

    if (!resolvedInvocation)
    {
        return EXIT_FAILURE;
    }

    const auto resolvedInvocationBinding = ue::contributions::ContributionBinding::Create(
        *admissionContract, resolvedInvocation->Contribution);

    if (!resolvedInvocationBinding)
    {
        return EXIT_FAILURE;
    }

    const std::array invocationEndpoints{*executableDurationEndpoint};
    const auto resolvedInvocationEndpoint =
        ue::invocation::FindInvocationEndpoint(*resolvedInvocationBinding, invocationEndpoints);

    if (!resolvedInvocationEndpoint)
    {
        return EXIT_FAILURE;
    }

    const ue::invocation::SInvocationPolicy compositionPolicy{
        .Admit = [](const ue::contributions::ContributionBinding& binding,
                    const ue::invocation::InvocationEndpoint& endpoint,
                    ue::contract::ArgumentSequenceView,
                    ue::contract::SArgumentValidationPolicy) -> ue::TResult<void>
        {
            if (endpoint.State().TryGet<ue::information::NativeConversion>() == nullptr ||
                &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor())
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }};

    const auto composedSeconds =
        ue::invocation::Invoke(*resolvedInvocationBinding, *resolvedInvocationEndpoint,
                               durationArguments, compositionPolicy);

    if (!composedSeconds)
    {
        return EXIT_FAILURE;
    }

    const auto composedSignature = ue::contract::ContractSignature::Create(
        ue::contract::ContractDescriptor::Create(
            ue::information::ContractId::Parse("example.composed_duration").value(), {1, 0, 0})
            .value(),
        {ue::contract::InformationRequirement::Create("seconds", *secondsAssociation,
                                                      ue::contract::EInformationPresence::Required)
             .value()},
        {ue::contract::InformationRequirement::Create("milliseconds", *nativeRepresentation,
                                                      ue::contract::EInformationPresence::Required)
             .value()});

    if (!composedSignature)
    {
        return EXIT_FAILURE;
    }

    const auto composedDeclarations = ue::contract::ContractDeclarations::Create(
        composedSignature->Descriptor(), {},
        {.Effects = ue::contract::EDeclarationCoverage::Complete,
         .Authority = ue::contract::EDeclarationCoverage::Complete});

    if (!composedDeclarations)
    {
        return EXIT_FAILURE;
    }

    const auto composedContract = ue::contract::ContractView::Create(
        *composedSignature, {.Declarations = std::cref(*composedDeclarations)});
    const auto composedDescriptor = ue::contributions::ContributionDescriptor::Create(
        ue::information::ContributionId::Parse("example.composed_duration.native").value(),
        {1, 0, 0}, *durationContributionKind);

    if (!composedContract || !composedDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto composedContribution =
        ue::contributions::ContributionView::Create(*composedDescriptor, *composedContract);

    if (!composedContribution)
    {
        return EXIT_FAILURE;
    }

    const auto composedBinding =
        ue::contributions::ContributionBinding::Create(*composedContract, *composedContribution);
    const auto composedEndpoint = ue::invocation::InvocationEndpoint::Create(
        *composedContribution,
        [](ue::information::ValueView state, ue::contract::ArgumentSequenceView inputs,
           ue::invocation::InvocationOutputWriter& writer) -> ue::TResult<void>
        {
            const auto* converter = state.TryGet<ue::information::NativeConversion>();

            if (converter == nullptr || inputs.size() != 1)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            auto converted = converter->Convert(inputs.front().Value);

            if (!converted)
            {
                return std::unexpected(converted.error());
            }

            return writer.Add("milliseconds", std::move(*converted));
        },
        ue::information::ValueView::Borrow(*reverseConverter));

    if (!composedBinding || !composedEndpoint)
    {
        return EXIT_FAILURE;
    }

    const auto composedMilliseconds = ue::invocation::Invoke(
        *composedBinding, *composedEndpoint, composedSeconds->Arguments(), compositionPolicy);

    if (!composedMilliseconds)
    {
        return EXIT_FAILURE;
    }

    const auto* composedOutput = composedMilliseconds->Find("milliseconds");
    const auto* composedValue = composedOutput == nullptr
                                    ? nullptr
                                    : composedOutput->Value.NativeView().TryGet<std::int64_t>();

    if (composedValue == nullptr || *composedValue != milliseconds)
    {
        return EXIT_FAILURE;
    }

    int number = 42;

    const auto mutableView = ue::information::MutableValueView::Borrow(number);
    const auto view = mutableView.AsReadOnly();

    if (mutableView.TryGet<int>() != &number || view.TryGet<int>() != &number ||
        view.TryGet<double>() != nullptr)
    {
        return EXIT_FAILURE;
    }

    *mutableView.TryGet<int>() = 84;

    if (number != 84 || *view.TryGet<int>() != 84)
    {
        return EXIT_FAILURE;
    }

    auto owned = ue::information::Value::MakeCopyable<int>(42);

    const auto ownedView = owned.AsReadOnly();
    const auto* ownedNumber = ownedView.TryGet<int>();

    if (!owned.HasValue() || !owned.CanClone() || ownedNumber == nullptr || *ownedNumber != 42 ||
        ownedView.TryGet<double>() != nullptr)
    {
        return EXIT_FAILURE;
    }

    auto cloned = owned.Clone();

    if (!cloned)
    {
        return EXIT_FAILURE;
    }

    auto* clonedNumber = cloned->AsMutable().TryGet<int>();

    if (clonedNumber == nullptr || clonedNumber == ownedNumber || *clonedNumber != 42)
    {
        return EXIT_FAILURE;
    }

    *clonedNumber = 84;

    if (*ownedNumber != 42 || *clonedNumber != 84)
    {
        return EXIT_FAILURE;
    }

    const std::error_code error = ue::EErrorCode::InvalidState;

    if (!error || error.category().name() != std::string_view{"universal_engine"})
    {
        return EXIT_FAILURE;
    }

    std::array<char, 32> buffer{};

    ue::authority::FileReadAccess denied;

    const auto rejected = denied.Read(buffer);

    if (rejected || rejected.error() != std::make_error_code(std::errc::permission_denied))
    {
        return EXIT_FAILURE;
    }

    auto access = ue::authority::GrantFileRead("ue-sdk-fixture.txt");

    if (!access || !access->IsValid())
    {
        return EXIT_FAILURE;
    }

    const ue::TResult<std::size_t> read = access->Read(buffer);

    if (!read || std::string_view{buffer.data(), *read} != "Universal Engine")
    {
        return EXIT_FAILURE;
    }

    const auto end = access->Read(buffer);

    if (!end || *end != 0)
    {
        return EXIT_FAILURE;
    }

    const auto closed = access->Close();

    if (!closed || access->IsValid())
    {
        return EXIT_FAILURE;
    }

    const auto protectedSignature = ue::contract::ContractSignature::Create(
        ue::contract::ContractDescriptor::Create(
            ue::information::ContractId::Parse("example.protected_read").value(), {1, 0, 0})
            .value(),
        {}, {});

    if (!protectedSignature)
    {
        return EXIT_FAILURE;
    }

    const auto protectedDeclarations = ue::contract::ContractDeclarations::Create(
        protectedSignature->Descriptor(),
        {ue::contract::ContractProperty::Create(
             ue::information::ContractPropertyId::Parse("example.effect.read").value(),
             ue::contract::EContractPropertyKind::Effect)
             .value(),
         ue::contract::ContractProperty::Create(
             ue::information::ContractPropertyId::Parse("example.authority.read").value(),
             ue::contract::EContractPropertyKind::AuthorityRequirement)
             .value(),
         ue::contract::ContractProperty::Create(
             ue::information::ContractPropertyId::Parse("example.authority.resource").value(),
             ue::contract::EContractPropertyKind::AuthorityRequirement)
             .value()},
        {.Effects = ue::contract::EDeclarationCoverage::Complete,
         .Authority = ue::contract::EDeclarationCoverage::Complete});

    auto protectedFile = ue::authority::GrantFileRead("ue-sdk-fixture.txt");

    if (!protectedDeclarations || !protectedFile)
    {
        return EXIT_FAILURE;
    }

    const auto protectedContract = ue::contract::ContractView::Create(
        *protectedSignature, {.Declarations = std::cref(*protectedDeclarations)});
    const auto protectedDescriptor = ue::contributions::ContributionDescriptor::Create(
        ue::information::ContributionId::Parse("example.protected_read.native").value(), {1, 0, 0},
        ue::information::ContributionKindId::Parse("example.native").value());

    if (!protectedContract || !protectedDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto protectedContribution =
        ue::contributions::ContributionView::Create(*protectedDescriptor, *protectedContract);

    if (!protectedContribution)
    {
        return EXIT_FAILURE;
    }

    const auto protectedBinding =
        ue::contributions::ContributionBinding::Create(*protectedContract, *protectedContribution);

    const auto& readEffect = protectedDeclarations->Properties()[0];
    const auto& readRequirement = protectedDeclarations->Properties()[1];
    const auto& resourceRequirement = protectedDeclarations->Properties()[2];

    auto protectedOperation =
        ue::authority::ProtectedOperation::Create<ue::authority::FileReadAccess, std::span<char>,
                                                  std::size_t, CheckProtectedFileTarget,
                                                  ReadProtectedFileTarget>(
            *protectedDeclarations, readEffect,
            ue::information::Value::Make<ue::authority::FileReadAccess>(std::move(*protectedFile)));

    if (!protectedBinding || !protectedOperation)
    {
        return EXIT_FAILURE;
    }

    const auto missingAuthority =
        ue::authority::CheckAuthority(*protectedOperation, readRequirement, {});

    if (missingAuthority ||
        missingAuthority.error() != std::make_error_code(std::errc::permission_denied))
    {
        return EXIT_FAILURE;
    }

    auto readGrant = ue::authority::AuthorityGrant::Issue(*protectedOperation, readRequirement);
    const auto resourceGrant =
        ue::authority::AuthorityGrant::Issue(*protectedOperation, resourceRequirement);

    if (!readGrant || !resourceGrant)
    {
        return EXIT_FAILURE;
    }

    const auto heldGrant = std::move(*readGrant);
    const std::array readScope{std::cref(heldGrant)};
    const std::array completeScope{std::cref(heldGrant), std::cref(*resourceGrant)};
    std::span<char> protectedDestination{buffer};
    std::size_t protectedCount = 0;

    if (readGrant->HasValue() ||
        !ue::authority::CheckAuthority(*protectedOperation, readRequirement, readScope) ||
        !protectedOperation->CheckRequest(
            ue::information::ValueView::Borrow(protectedDestination),
            ue::information::MutableValueView::Borrow(protectedCount)))
    {
        return EXIT_FAILURE;
    }

    const std::array effectRequirements{std::cref(readRequirement), std::cref(resourceRequirement)};
    const std::array effectBinding{
        ue::authority::SEffectBinding{*protectedOperation, effectRequirements}};

    const auto effectMapping =
        ue::authority::EffectBindings::Create(*protectedContribution, effectBinding);

    if (!effectMapping || !effectMapping->CheckBinding(*protectedBinding))
    {
        return EXIT_FAILURE;
    }

    const auto partialAuthority = effectMapping->CheckAuthority(readScope);

    if (partialAuthority ||
        partialAuthority.error() != std::make_error_code(std::errc::permission_denied) ||
        !effectMapping->CheckAuthority(completeScope) ||
        !effectMapping->CheckEffectAuthority(*protectedOperation, completeScope))
    {
        return EXIT_FAILURE;
    }

    struct SProtectedReadState
    {
        const ue::authority::ProtectedOperation* Operation;
        std::span<char> Destination;
        std::size_t* Count;
    };

    buffer.fill('\0');
    const SProtectedReadState protectedState{&*protectedOperation, protectedDestination,
                                             &protectedCount};

    const auto protectedEndpoint = ue::invocation::ProtectedInvocationEndpoint::Create(
        *effectMapping,
        [](ue::information::ValueView state, ue::contract::ArgumentSequenceView,
           ue::invocation::ProtectedEffectAccess& effects,
           ue::invocation::InvocationOutputWriter&) -> ue::TResult<void>
        {
            const auto* readState = state.TryGet<SProtectedReadState>();

            if (readState == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            return effects.Perform(*readState->Operation,
                                   ue::information::ValueView::Borrow(readState->Destination),
                                   ue::information::MutableValueView::Borrow(*readState->Count));
        },
        ue::information::ValueView::Borrow(protectedState));

    if (!protectedEndpoint)
    {
        return EXIT_FAILURE;
    }

    const ue::invocation::SProtectedInvocationPolicy protectedPolicy{
        .Admit = [](const ue::contributions::ContributionBinding& binding,
                    const ue::invocation::ProtectedInvocationEndpoint& endpoint,
                    ue::contract::ArgumentSequenceView inputs, ue::authority::AuthorityScopeView,
                    ue::contract::SArgumentValidationPolicy) -> ue::TResult<void>
        {
            if (!inputs.empty() || endpoint.State().TryGet<SProtectedReadState>() == nullptr ||
                &binding.Contribution().Descriptor() !=
                    &endpoint.Effects().Contribution().Descriptor())
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }

            return {};
        }};

    const auto deniedProtected = ue::invocation::InvokeProtected(
        *protectedBinding, *protectedEndpoint, {}, readScope, protectedPolicy);

    if (deniedProtected ||
        deniedProtected.error().Phase != ue::invocation::EInvocationPhase::Admission ||
        deniedProtected.error().Error != std::make_error_code(std::errc::permission_denied) ||
        deniedProtected.error().BehaviorCalled() || protectedCount != 0 || buffer.front() != '\0')
    {
        return EXIT_FAILURE;
    }

    const auto allowedProtected = ue::invocation::InvokeProtected(
        *protectedBinding, *protectedEndpoint, {}, completeScope, protectedPolicy);

    if (!allowedProtected || !allowedProtected->Arguments().empty() ||
        protectedCount != std::string_view{"Universal Engine"}.size() ||
        std::string_view{buffer.data(), protectedCount} != "Universal Engine")
    {
        return EXIT_FAILURE;
    }

    auto protectedSecondFile = ue::authority::GrantFileRead("ue-sdk-protected-second-fixture.txt");

    const auto protectedSecondDescriptor = ue::contributions::ContributionDescriptor::Create(
        ue::information::ContributionId::Parse("example.protected_read.second").value(), {1, 0, 0},
        ue::information::ContributionKindId::Parse("example.native").value());

    if (!protectedSecondFile || !protectedSecondDescriptor)
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondContribution =
        ue::contributions::ContributionView::Create(*protectedSecondDescriptor, *protectedContract);

    ue::contributions::ContributionCatalog protectedCatalog;

    if (!protectedSecondContribution ||
        !protectedCatalog.Register(*protectedContribution,
                                   ue::contributions::EContributionAvailability::Available) ||
        !protectedCatalog.Register(*protectedSecondContribution,
                                   ue::contributions::EContributionAvailability::Available))
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondResolved = ue::contributions::ResolveExplicit(
        protectedCatalog.Entries(), protectedSecondDescriptor->Id(), {1, 0, 0},
        {*protectedContract});

    if (!protectedSecondResolved)
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondBinding = ue::contributions::ContributionBinding::Create(
        *protectedContract, protectedSecondResolved->Contribution);

    auto protectedSecondOperation =
        ue::authority::ProtectedOperation::Create<ue::authority::FileReadAccess, std::span<char>,
                                                  std::size_t, CheckProtectedFileTarget,
                                                  ReadProtectedFileTarget>(
            *protectedDeclarations, readEffect,
            ue::information::Value::Make<ue::authority::FileReadAccess>(
                std::move(*protectedSecondFile)));

    if (!protectedSecondBinding || !protectedSecondOperation)
    {
        return EXIT_FAILURE;
    }

    auto protectedSecondGrant = ue::authority::SControlledAuthority::Issue(
        *protectedSecondOperation, readRequirement, {.DelegationDepth = 1});
    const auto protectedSecondResourceGrant =
        ue::authority::AuthorityGrant::Issue(*protectedSecondOperation, resourceRequirement);

    if (!protectedSecondGrant || !protectedSecondResourceGrant)
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondChild =
        ue::authority::SControlledAuthority::Delegate(protectedSecondGrant->Grant);

    if (!protectedSecondChild || !protectedSecondChild->Grant.Restrictions() ||
        protectedSecondChild->Grant.Restrictions()->DelegationDepth != 0)
    {
        return EXIT_FAILURE;
    }

    const std::array protectedSecondScope{std::cref(protectedSecondChild->Grant),
                                          std::cref(*protectedSecondResourceGrant)};
    const std::array protectedSecondMapping{
        ue::authority::SEffectBinding{*protectedSecondOperation, effectRequirements}};
    const auto protectedSecondEffects =
        ue::authority::EffectBindings::Create(*protectedSecondContribution, protectedSecondMapping);

    if (!protectedSecondEffects)
    {
        return EXIT_FAILURE;
    }

    std::array<char, 32> protectedSecondBuffer;
    protectedSecondBuffer.fill('#');
    const auto protectedSecondBefore = protectedSecondBuffer;
    std::size_t protectedSecondCount = 99;

    const SProtectedReadState protectedSecondState{
        &*protectedSecondOperation, std::span<char>{protectedSecondBuffer}, &protectedSecondCount};
    const auto protectedSecondEndpoint = ue::invocation::ProtectedInvocationEndpoint::Create(
        *protectedSecondEffects, protectedEndpoint->Operation(),
        ue::information::ValueView::Borrow(protectedSecondState));

    if (!protectedSecondEndpoint)
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondDenied = ue::invocation::InvokeProtected(
        *protectedSecondBinding, *protectedSecondEndpoint, {}, completeScope, protectedPolicy);

    if (protectedSecondDenied ||
        protectedSecondDenied.error().Phase != ue::invocation::EInvocationPhase::Admission ||
        protectedSecondDenied.error().Error != std::errc::permission_denied ||
        protectedSecondDenied.error().BehaviorCalled() ||
        protectedSecondBuffer != protectedSecondBefore || protectedSecondCount != 99)
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondExpired = ue::authority::SControlledAuthority::Delegate(
        protectedSecondGrant->Grant, {.ExpiresAt = std::chrono::steady_clock::time_point::min()});

    if (!protectedSecondExpired)
    {
        return EXIT_FAILURE;
    }

    const std::array protectedSecondExpiredScope{std::cref(protectedSecondExpired->Grant),
                                                 std::cref(*protectedSecondResourceGrant)};
    const std::array protectedSecondReadOnlyScope{std::cref(protectedSecondChild->Grant)};
    const std::array protectedSecondAlternatives{std::cref(protectedSecondExpired->Grant),
                                                 std::cref(protectedSecondChild->Grant),
                                                 std::cref(*protectedSecondResourceGrant)};

    const ue::execution::ExecutionContextView context{
        ue::information::ValueView::Borrow(protectedSecondCount), protectedSecondAlternatives};
    const auto selectedContext = context.Restrict(protectedSecondScope, context.Information());
    const auto completeContext = context.Restrict(protectedSecondAlternatives);
    const auto refusedContext = context.Restrict(readScope);

    if (!selectedContext || !completeContext || refusedContext ||
        refusedContext.error() != std::errc::permission_denied ||
        selectedContext->Information().TryGet<std::size_t>() != &protectedSecondCount ||
        completeContext->Information().HasValue())
    {
        return EXIT_FAILURE;
    }

    for (const auto scope : {ue::authority::AuthorityScopeView{protectedSecondExpiredScope},
                             ue::authority::AuthorityScopeView{protectedSecondReadOnlyScope}})
    {
        const auto refused = ue::invocation::InvokeProtected(
            *protectedSecondBinding, *protectedSecondEndpoint, {}, scope, protectedPolicy);

        if (refused || refused.error().Phase != ue::invocation::EInvocationPhase::Admission ||
            refused.error().Error != std::errc::permission_denied ||
            refused.error().BehaviorCalled() || protectedSecondBuffer != protectedSecondBefore ||
            protectedSecondCount != 99)
        {
            return EXIT_FAILURE;
        }
    }

    const auto protectedSecondAllowed =
        ue::invocation::InvokeProtected(*protectedSecondBinding, *protectedSecondEndpoint, {},
                                        completeContext->Authority(), protectedPolicy);

    constexpr std::string_view ProtectedSecondContent = "Replacement resource";

    if (!protectedSecondAllowed || !protectedSecondAllowed->Arguments().empty() ||
        protectedSecondCount != ProtectedSecondContent.size() ||
        std::string_view{protectedSecondBuffer.data(), protectedSecondCount} !=
            ProtectedSecondContent ||
        protectedSecondBuffer[ProtectedSecondContent.size()] != '#')
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondRevokedBefore = protectedSecondBuffer;
    const auto protectedSecondRevokedCount = protectedSecondCount;

    if (!protectedSecondGrant->Revoker.Revoke() ||
        !protectedSecondChild->Grant.Matches(*protectedSecondOperation, readRequirement) ||
        protectedSecondChild->Grant.IsApplicable(*protectedSecondOperation, readRequirement))
    {
        return EXIT_FAILURE;
    }

    const auto protectedSecondRevoked =
        ue::invocation::InvokeProtected(*protectedSecondBinding, *protectedSecondEndpoint, {},
                                        selectedContext->Authority(), protectedPolicy);

    if (protectedSecondRevoked ||
        protectedSecondRevoked.error().Phase != ue::invocation::EInvocationPhase::Admission ||
        protectedSecondRevoked.error().Error != std::errc::permission_denied ||
        protectedSecondRevoked.error().BehaviorCalled() ||
        protectedSecondBuffer != protectedSecondRevokedBefore ||
        protectedSecondCount != protectedSecondRevokedCount)
    {
        return EXIT_FAILURE;
    }

    const auto version = ue::GetVersion();

    std::cout << "Universal Engine " << version.Major << '.' << version.Minor << '.'
              << version.Patch << '\n';

    std::cout.flush();

    return std::cout ? EXIT_SUCCESS : EXIT_FAILURE;
}
