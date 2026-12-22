#pragma once

#include <ue/boundary/FramedEndpoint.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>
#include <ue/process/ExternalProcess.hpp>
#include <ue/process/ExternalProtocol.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <typeinfo>
#include <utility>
#include <vector>

namespace ue::process
{
    enum class ESessionAdmissionPhase
    {
        Negotiation,
        Invocation,
        Effect
    };

    // Host re-evaluates current trust, environment and authorization for the
    // exact owned child, host-selected origin and (when applicable) contribution.
    using SessionAdmission = bool (*)(const ExternalProcess&, const information::ExtensionId&,
                                      const contributions::ContributionDescriptor*,
                                      ESessionAdmissionPhase, void*) noexcept;

    struct SSessionPolicy
    {
        SessionAdmission Authorize = nullptr;
        void* Context = nullptr;
    };

    struct SInteractionControl
    {
        std::stop_token Stop{};
        execution::OptionalDeadline Deadline = std::nullopt;
    };

    enum class ESessionOpenPhase
    {
        Preparation,
        Launch,
        Negotiation,
        Publication
    };

    struct SSessionOpenFailure
    {
        ESessionOpenPhase Phase;
        std::error_code Error;
        bool NativeCodeMayHaveRun = false;
        std::error_code CleanupError{};
        std::optional<SProcessLaunchFailure> LaunchFailure{};
    };

    enum class EExternalOutcome
    {
        NotDispatched,
        ConfirmedFailure,
        ConfirmedSuccess,
        Indeterminate
    };

    struct SExternalInvocationFailure
    {
        invocation::SInvocationFailure Failure;
        EExternalOutcome Outcome = EExternalOutcome::NotDispatched;
        std::optional<interaction::ERemoteFailure> RemoteFailure{};
    };

    using ExternalInvocationResult =
        std::expected<invocation::InvocationOutputs, SExternalInvocationFailure>;

    // Optional trusted-child session. Definitions are stable host-owned
    // borrows. Entries and bindings borrow this immovable owner. Externally
    // synchronize observations/destruction against all mutation. Concurrent or
    // reentrant invocation and Close calls are refused, not queued.
    class ExternalSession final
    {
    public:
        ExternalSession(const ExternalSession&) = delete;
        ExternalSession(ExternalSession&&) = delete;
        ExternalSession& operator=(const ExternalSession&) = delete;
        ExternalSession& operator=(ExternalSession&&) = delete;

        // Consumes preparation and host origin. No session/catalog is exposed
        // unless negotiation and validation of the entire catalog succeeds.
        [[nodiscard]] static std::expected<std::unique_ptr<ExternalSession>, SSessionOpenFailure>
        Open(PreparedProcess prepared, information::ExtensionId origin,
             std::span<const contract::ContractView> contracts, SProcessPolicy processPolicy,
             SEndpointTransferPolicy transferPolicy, SSessionPolicy sessionPolicy,
             SInteractionControl control = {})
        {
            using enum ESessionOpenPhase;
            if (!origin.HasValue() || contracts.empty() || !sessionPolicy.Authorize)
                return std::unexpected(SSessionOpenFailure{Preparation, Invalid()});
            if (const auto interrupted = Interruption(control); interrupted)
                return std::unexpected(SSessionOpenFailure{Preparation, interrupted});
            auto pair = boundary::LocalEndpoint::CreatePair();
            if (!pair)
                return std::unexpected(SSessionOpenFailure{Preparation, pair.error()});
            auto child = ExternalProcess::LaunchWithEndpoint(std::move(prepared), processPolicy,
                                                             std::move((*pair)[1]), transferPolicy);
            if (!child)
                return std::unexpected(SSessionOpenFailure{
                    Launch, child.error().Error, child.error().NativeCodeMayHaveRun,
                    child.error().CleanupError, child.error()});
            std::unique_ptr<ExternalSession> session;
            auto phase = Negotiation;
            const auto fail = [&](std::error_code error)
            {
                // No native operation remains outstanding here. Close the
                // channel before the preauthorized abandonment cleanup.
                std::error_code cleanup;
                if (session)
                {
                    const auto closed = session->Close();
                    if (!closed)
                        cleanup = closed.error();
                }
                else
                {
                    (*pair)[0].Close();
                    const auto closed = child->Cleanup();
                    if (!closed)
                        cleanup = closed.error();
                }
                return std::unexpected(SSessionOpenFailure{phase, error, true, cleanup});
            };
            try
            {
                session.reset(new ExternalSession{std::move(*child), std::move((*pair)[0]),
                                                  std::move(origin)});
                if (const auto admitted = session->Admit(
                        sessionPolicy, nullptr, ESessionAdmissionPhase::Negotiation, control);
                    !admitted)
                    return fail(admitted.error());
                const auto sent = session->Send({interaction::EMessage::Hello, 0, {}}, control);
                if (sent.Stop != execution::ETransferStop::Completed)
                    return fail(TransferError(sent));
                const auto reply = session->Receive(control);
                if (!reply)
                    return fail(reply.error());
                if (reply->Kind != interaction::EMessage::Catalog || reply->Request != 0)
                    return fail(ProtocolError());
                if (const auto admitted = session->Admit(
                        sessionPolicy, nullptr, ESessionAdmissionPhase::Negotiation, control);
                    !admitted)
                    return fail(admitted.error());
                phase = Publication;
                if (const auto published = session->Publish(reply->Payload, contracts); !published)
                    return fail(published.error());
                if (const auto interrupted = Interruption(control); interrupted)
                    return fail(interrupted);
                session->Active_ = true;
                return session;
            }
            catch (const std::bad_alloc&)
            {
                return fail(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return fail(make_error_code(EErrorCode::InvalidState));
            }
        }

        [[nodiscard]] bool IsActive() const noexcept
        {
            return Active_;
        }

        [[nodiscard]] std::uint64_t ProcessId() const noexcept
        {
            return Child_.Id();
        }

        [[nodiscard]] std::span<const contributions::SContributionRegistration>
        Entries() const noexcept
        {
            return Active_ ? Catalog_.Entries()
                           : std::span<const contributions::SContributionRegistration>{};
        }

        [[nodiscard]] TResult<std::vector<contributions::SContributionRegistration>>
        Discover(const contributions::SContributionQuery& query = {}) const
        {
            if (!Active_)
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            try
            {
                return Catalog_.Discover(query);
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        [[nodiscard]] ExternalInvocationResult
        Invoke(const contributions::ContributionBinding& binding,
               contract::ArgumentSequenceView inputs, SSessionPolicy sessionPolicy,
               invocation::SInvocationPolicy policy = {}, SInteractionControl control = {})
        {
            return InvokeChecked(binding, interaction::EProfile::Scalar, sessionPolicy, control,
                                 [&](CallState& state) -> invocation::InvocationResult
                                 {
                                     const auto endpoint = invocation::InvocationEndpoint::Create(
                                         binding.Contribution(), &CallScalar,
                                         information::ValueView::Borrow(state));
                                     if (!endpoint)
                                         return AdmissionFailure(endpoint.error());
                                     return invocation::Invoke(binding, *endpoint, inputs, policy);
                                 });
        }

        [[nodiscard]] ExternalInvocationResult
        InvokeProtected(const contributions::ContributionBinding& binding,
                        contract::ArgumentSequenceView inputs, SSessionPolicy sessionPolicy,
                        authority::EffectBindings effects, authority::AuthorityScopeView scope,
                        invocation::SProtectedInvocationPolicy policy = {},
                        SInteractionControl control = {})
        {
            return InvokeChecked(
                binding, interaction::EProfile::ProtectedScalar, sessionPolicy, control,
                [&](CallState& state) -> invocation::InvocationResult
                {
                    if (effects.Bindings().size() != 1)
                        return AdmissionFailure(Unsupported());
                    state.Effect = &effects.Bindings().front().Operation.get();
                    std::uint64_t request = 0;
                    std::uint64_t response = 0;
                    if (const auto checked = state.Effect->CheckRequest(
                            information::ValueView::Borrow(request),
                            information::MutableValueView::Borrow(response));
                        !checked)
                        return AdmissionFailure(checked.error());
                    const auto endpoint = invocation::ProtectedInvocationEndpoint::Create(
                        effects, &CallProtected, information::ValueView::Borrow(state));
                    if (!endpoint)
                        return AdmissionFailure(endpoint.error());
                    return invocation::InvokeProtected(binding, *endpoint, inputs, scope, policy);
                });
        }

        // Observations are explicit. A deadline expiring does not stop the child.
        // A confirmed exit withdraws availability but retains native ownership
        // until Close. No concurrent invocation or observation is admitted.
        [[nodiscard]] TResult<std::optional<SProcessExit>>
        WaitExit(execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            const BusyScope guard{Busy_};
            if (!guard.Acquired)
                return std::unexpected(Busy());
            if (!Child_.Id())
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            const auto result = Child_.Wait(deadline);
            if (result && *result)
                Invalidate();
            return result;
        }

        [[nodiscard]] TResult<std::optional<SProcessExit>> ObserveExit() noexcept
        {
            return WaitExit(execution::MonotonicClock::now());
        }

        // Closes the channel, then performs Task 061 preauthorized abandonment
        // cleanup and release. May block; on failure the owner retains the child
        // for explicit recovery. A broken channel alone does not confirm exit.
        [[nodiscard]] TResult<void> Close() noexcept
        {
            const BusyScope guard{Busy_};
            if (!guard.Acquired)
                return std::unexpected(Busy());
            Invalidate();
            if (!Child_.Id())
                return {};
            if (const auto cleaned = Child_.Cleanup(); !cleaned)
                return cleaned;
            return Child_.Release();
        }

    private:
        struct BusyScope
        {
            std::atomic_bool& Flag;
            const bool Acquired = !Flag.exchange(true, std::memory_order_acquire);
            ~BusyScope()
            {
                if (Acquired)
                    Flag.store(false, std::memory_order_release);
            }
        };

        struct Entry
        {
            contributions::ContributionDescriptor Descriptor;
            contract::ContractView Contract;
            interaction::EProfile Profile;
            std::uint16_t Ordinal;
        };

        struct CallState
        {
            ExternalSession& Session;
            const Entry& Selected;
            const information::NativeRepresentation& Output;
            SSessionPolicy Policy;
            SInteractionControl Control;
            const authority::ProtectedOperation* Effect = nullptr;
            mutable EExternalOutcome Outcome = EExternalOutcome::NotDispatched;
            mutable std::optional<interaction::ERemoteFailure> RemoteFailure{};
        };

        ExternalSession(ExternalProcess child, boundary::LocalEndpoint endpoint,
                        information::ExtensionId origin) noexcept
            : Child_(std::move(child)), Channel_(std::move(endpoint), interaction::BodyLimit),
              Origin_(std::move(origin))
        {
        }

        static std::error_code Invalid() noexcept
        {
            return std::make_error_code(std::errc::invalid_argument);
        }

        static std::error_code Denied() noexcept
        {
            return std::make_error_code(std::errc::permission_denied);
        }

        static std::error_code Unsupported() noexcept
        {
            return std::make_error_code(std::errc::operation_not_supported);
        }

        static std::error_code Busy() noexcept
        {
            return std::make_error_code(std::errc::device_or_resource_busy);
        }

        static std::error_code ProtocolError() noexcept
        {
            return std::make_error_code(std::errc::protocol_error);
        }

        static std::error_code Interruption(const SInteractionControl& control) noexcept
        {
            if (control.Stop.stop_requested())
                return std::make_error_code(std::errc::operation_canceled);
            if (execution::IsExpired(control.Deadline, execution::MonotonicClock::now()))
                return std::make_error_code(std::errc::timed_out);
            return {};
        }

        static std::error_code
        TransferError(const boundary::SLocalTransferProgress& progress) noexcept
        {
            return progress.Error ? progress.Error
                                  : std::make_error_code(std::errc::connection_reset);
        }

        static std::unexpected<invocation::SInvocationFailure>
        AdmissionFailure(std::error_code error) noexcept
        {
            return std::unexpected(
                invocation::SInvocationFailure{invocation::EInvocationPhase::Admission, error});
        }

        [[nodiscard]] TResult<void> Admit(SSessionPolicy policy, const Entry* selected,
                                          ESessionAdmissionPhase phase,
                                          const SInteractionControl& control) noexcept
        {
            if (const auto interrupted = Interruption(control); interrupted)
                return std::unexpected(interrupted);
            if (!policy.Authorize ||
                !policy.Authorize(Child_, Origin_, selected ? &selected->Descriptor : nullptr,
                                  phase, policy.Context))
                return std::unexpected(Denied());
            if (const auto interrupted = Interruption(control); interrupted)
                return std::unexpected(interrupted);
            return {};
        }

        [[nodiscard]] boundary::SLocalTransferProgress
        Send(const interaction::SMessageView& message, const SInteractionControl& control) noexcept
        {
            std::array<std::byte, interaction::EnvelopeSize + 10> scratch{};
            std::array<std::byte, interaction::ScalarFrameCapacity> frame{};
            const auto size = interaction::EncodeMessage(message, scratch, frame);
            if (!size)
                return {0, execution::ETransferStop::Failed, size.error(), true};
            return Channel_.Send(std::span{frame}.first(*size), control.Stop, control.Deadline);
        }

        [[nodiscard]] TResult<interaction::SMessageView> Receive(const SInteractionControl& control)
        {
            const auto received = Channel_.Receive(Incoming_, control.Stop, control.Deadline);
            if (received.Stop != execution::ETransferStop::Completed)
                return std::unexpected(TransferError(received));
            return interaction::DecodeMessage(Incoming_);
        }

        // No public catalog escapes before successful Open; any partial staging
        // is private and destroyed on failure. Descriptor addresses stay stable.
        [[nodiscard]] TResult<void> Publish(std::span<const std::byte> payload,
                                            std::span<const contract::ContractView> contracts)
        {
            const auto count = interaction::CatalogCount(payload);
            if (!count)
                return std::unexpected(count.error());
            Entries_.reserve(*count);
            for (std::size_t ordinal = 0; ordinal < *count; ++ordinal)
            {
                const auto description = interaction::DecodeDescription(payload.subspan(
                    2 + ordinal * interaction::DescriptionSize, interaction::DescriptionSize));
                if (!description)
                    return std::unexpected(description.error());
                std::optional<contract::ContractView> match;
                for (auto offered : contracts)
                {
                    if (const auto checked = offered.CheckAssociations(); !checked)
                        return std::unexpected(checked.error());
                    const auto& descriptor = offered.Signature().Descriptor();
                    if (descriptor.Id().Text() != description->Contract ||
                        !information::VersionsEqual(descriptor.Version(),
                                                    description->ContractVersion))
                        continue;
                    if (match)
                        return std::unexpected(make_error_code(EErrorCode::Ambiguous));
                    match = offered;
                }
                if (!match)
                    return std::unexpected(make_error_code(EErrorCode::NotFound));
                if (!Supports(*match, description->Profile))
                    return std::unexpected(Unsupported());
                auto id = information::ContributionId::Parse(description->Identity);
                auto kind = information::ContributionKindId::Parse(description->Kind);
                if (!id || !kind)
                    return std::unexpected(ProtocolError());
                auto descriptor = contributions::ContributionDescriptor::Create(
                    std::move(*id), description->Version, std::move(*kind), Origin_);
                if (!descriptor)
                    return std::unexpected(descriptor.error());
                auto entry = std::make_unique<Entry>(Entry{std::move(*descriptor), *match,
                                                           description->Profile,
                                                           static_cast<std::uint16_t>(ordinal)});
                const auto view = contributions::ContributionView::Create(
                    std::cref(entry->Descriptor), entry->Contract);
                if (!view)
                    return std::unexpected(view.error());
                if (const auto registered = Catalog_.Register(
                        *view, contributions::EContributionAvailability::Available);
                    !registered)
                    return registered;
                Entries_.push_back(std::move(entry));
            }
            return {};
        }

        // Only the representative portable scalar profiles. M03 remains the
        // authority on compatibility, content, conditions, and effect admission.
        [[nodiscard]] static bool Supports(contract::ContractView view,
                                           interaction::EProfile profile) noexcept
        {
            if (!contract::CompareContracts(view, view))
                return false;
            const auto inputs = view.Signature().Inputs();
            const auto outputs = view.Signature().Outputs();
            if (inputs.size() != 1 || outputs.size() != 1)
                return false;
            const auto scalar =
                [](const contract::InformationRequirement& requirement, std::string_view name)
            {
                const auto* representation = requirement.Representation();
                return requirement.Name() == name && requirement.IsRequired() && representation &&
                       representation->NativeType() &&
                       *representation->NativeType() == typeid(std::uint64_t);
            };
            if (!scalar(inputs.front(), "input") || !scalar(outputs.front(), "output"))
                return false;
            const auto* declarations = view.Declarations();
            if (!declarations ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete)
                return false;
            std::size_t effects = 0;
            std::size_t requirements = 0;
            for (const auto& property : declarations->Properties())
            {
                effects += property.Kind() == contract::EContractPropertyKind::Effect ? 1U : 0U;
                requirements +=
                    property.Kind() == contract::EContractPropertyKind::AuthorityRequirement ? 1U
                                                                                             : 0U;
            }
            return (profile == interaction::EProfile::Scalar && effects == 0 &&
                    requirements == 0) ||
                   (profile == interaction::EProfile::ProtectedScalar && effects == 1 &&
                    requirements > 0);
        }

        void Invalidate() noexcept
        {
            Active_ = false;
            Channel_.Close();
            // Old bindings retain their definition associations, not operational availability.
            for (const auto& entry : Entries_)
                (void)Catalog_.SetAvailability(
                    entry->Descriptor.Id(), entry->Descriptor.Version(),
                    contributions::EContributionAvailability::Unavailable);
        }

        [[nodiscard]] static std::error_code
        RemoteError(interaction::ERemoteFailure status) noexcept
        {
            switch (status)
            {
            case interaction::ERemoteFailure::InvalidInput:
                return Invalid();
            case interaction::ERemoteFailure::ResourceExhausted:
                return std::make_error_code(std::errc::not_enough_memory);
            case interaction::ERemoteFailure::ExecutionFailed:
                return std::make_error_code(std::errc::io_error);
            }
            return ProtocolError();
        }

        [[nodiscard]] TResult<std::uint64_t> Dispatch(const CallState& state, std::uint64_t input,
                                                      invocation::ProtectedEffectAccess* access)
        {
            using enum interaction::EMessage;
            if (const auto admitted = Admit(state.Policy, &state.Selected,
                                            ESessionAdmissionPhase::Invocation, state.Control);
                !admitted)
                return std::unexpected(admitted.error());
            if (NextRequest_ == 0)
            {
                Invalidate();
                return std::unexpected(std::make_error_code(std::errc::value_too_large));
            }
            const auto id = NextRequest_++;
            std::array<std::byte, 10> payload{};
            boundary::detail::WriteUnsigned(std::span{payload}.first(2), state.Selected.Ordinal);
            boundary::detail::WriteUnsigned(std::span{payload}.subspan(2), input);
            state.Outcome = EExternalOutcome::Indeterminate;
            const auto sent = Send({Invoke, id, payload}, state.Control);
            const auto fail = [&](std::error_code error) -> TResult<std::uint64_t>
            {
                Invalidate();
                return std::unexpected(error);
            };
            if (sent.Stop != execution::ETransferStop::Completed)
            {
                if (sent.ProgressKnown && sent.Transferred == 0)
                    state.Outcome = EExternalOutcome::NotDispatched;
                return fail(TransferError(sent));
            }
            bool performed = false;
            for (;;)
            {
                const auto message = Receive(state.Control);
                if (!message)
                    return fail(message.error());
                if (message->Request != id)
                    return fail(ProtocolError());
                const auto value = boundary::DecodeUInt64(message->Payload);
                if (!value)
                    return fail(ProtocolError());
                if (message->Kind == Result)
                {
                    state.Outcome = EExternalOutcome::ConfirmedSuccess;
                    return *value;
                }
                if (message->Kind == Failure)
                {
                    state.Outcome = EExternalOutcome::ConfirmedFailure;
                    state.RemoteFailure = static_cast<interaction::ERemoteFailure>(*value);
                    return std::unexpected(RemoteError(*state.RemoteFailure));
                }
                if (message->Kind != Effect || !access || !state.Effect || performed)
                    return fail(ProtocolError());
                performed = true;
                if (const auto admitted = Admit(state.Policy, &state.Selected,
                                                ESessionAdmissionPhase::Effect, state.Control);
                    !admitted)
                    return fail(admitted.error());
                std::uint64_t response = 0;
                const auto effect =
                    access->Perform(*state.Effect, information::ValueView::Borrow(*value),
                                    information::MutableValueView::Borrow(response));
                if (!effect)
                    return fail(effect.error());
                if (const auto interrupted = Interruption(state.Control); interrupted)
                    return fail(interrupted);
                const auto encoded = boundary::EncodeUInt64(response);
                const auto replied = Send({EffectReply, id, encoded}, state.Control);
                if (replied.Stop != execution::ETransferStop::Completed)
                    return fail(TransferError(replied));
            }
        }

        [[nodiscard]] static TResult<void> Call(const CallState& state,
                                                contract::ArgumentSequenceView inputs,
                                                invocation::InvocationOutputWriter& writer,
                                                invocation::ProtectedEffectAccess* access)
        {
            if (inputs.size() != 1 || inputs.front().Name != "input")
                return std::unexpected(Invalid());
            const auto* input = inputs.front().Value.NativeView().TryGet<std::uint64_t>();
            if (!input)
                return std::unexpected(Invalid());
            const auto output = state.Session.Dispatch(state, *input, access);
            if (!output)
                return std::unexpected(output.error());
            auto value = information::SemanticValue::Bind(
                state.Output, information::Value::Make<std::uint64_t>(*output));
            if (!value)
                return std::unexpected(value.error());
            return writer.Add("output", std::move(*value));
        }

        [[nodiscard]] static TResult<void> CallScalar(information::ValueView state,
                                                      contract::ArgumentSequenceView inputs,
                                                      invocation::InvocationOutputWriter& writer)
        {
            const auto* call = state.TryGet<CallState>();
            if (!call)
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            return Call(*call, inputs, writer, nullptr);
        }

        [[nodiscard]] static TResult<void> CallProtected(information::ValueView state,
                                                         contract::ArgumentSequenceView inputs,
                                                         invocation::ProtectedEffectAccess& access,
                                                         invocation::InvocationOutputWriter& writer)
        {
            const auto* call = state.TryGet<CallState>();
            if (!call || !call->Effect)
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            return Call(*call, inputs, writer, &access);
        }

        template <typename Execute>
        [[nodiscard]] ExternalInvocationResult
        InvokeChecked(const contributions::ContributionBinding& binding,
                      interaction::EProfile profile, SSessionPolicy policy,
                      SInteractionControl control, const Execute& execute)
        {
            using invocation::EInvocationPhase;
            const auto refuse = [](std::error_code error)
            {
                return std::unexpected(
                    SExternalInvocationFailure{{EInvocationPhase::Admission, error}});
            };
            const BusyScope guard{Busy_};
            if (!guard.Acquired)
                return refuse(Busy());
            if (!Active_ || !Channel_.HasValue())
                return refuse(make_error_code(EErrorCode::InvalidState));
            if (const auto checked = binding.CheckAssociations(); !checked)
                return refuse(checked.error());
            const Entry* selected = nullptr;
            for (const auto& entry : Entries_)
                if (&entry->Descriptor == &binding.Contribution().Descriptor())
                    selected = entry.get();
            if (!selected)
                return refuse(make_error_code(EErrorCode::NotFound));
            const auto offered = binding.Contribution().Contract();
            if (!offered || &offered->Signature() != &selected->Contract.Signature() ||
                offered->Conditions() != selected->Contract.Conditions() ||
                offered->Declarations() != selected->Contract.Declarations() ||
                selected->Profile != profile || !Supports(binding.RequestedContract(), profile))
                return refuse(Unsupported());
            if (!policy.Authorize)
                return refuse(Denied());
            if (const auto interrupted = Interruption(control); interrupted)
                return refuse(interrupted);
            CallState state{
                *this, *selected,
                *binding.RequestedContract().Signature().Outputs().front().Representation(), policy,
                control};
            const auto exception = [&](std::error_code error)
            {
                if (state.Outcome == EExternalOutcome::Indeterminate)
                    Invalidate();
                return std::unexpected(SExternalInvocationFailure{
                    {state.Outcome == EExternalOutcome::NotDispatched ? EInvocationPhase::Admission
                                                                      : EInvocationPhase::Execution,
                     error},
                    state.Outcome,
                    state.RemoteFailure});
            };
            try
            {
                auto result = execute(state);
                if (!result)
                    return std::unexpected(SExternalInvocationFailure{result.error(), state.Outcome,
                                                                      state.RemoteFailure});
                return std::move(*result);
            }
            catch (const std::bad_alloc&)
            {
                return exception(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return exception(make_error_code(EErrorCode::InvalidState));
            }
        }

        // Channel destruction precedes child's preauthorized abandonment cleanup.
        ExternalProcess Child_;
        boundary::FramedEndpoint Channel_;
        information::ExtensionId Origin_;
        std::vector<std::byte> Incoming_;
        std::vector<std::unique_ptr<Entry>> Entries_;
        contributions::ContributionCatalog Catalog_;
        std::atomic_bool Busy_{false};
        std::uint64_t NextRequest_ = 1;
        bool Active_ = false;
    };
} // namespace ue::process
