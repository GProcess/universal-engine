#include "CompositionNative.hpp"

#include <algorithm>
#include <new>
#include <utility>

// Private optional-host adapter, not an installed API. Reuse the existing
// guarded native call path and the *current* M07 mediated effect access.
// No grant or raw producer entry point is retained by an endpoint.
namespace ue::extension::detail
{
    class NativeCompositionAccess final
    {
    public:
        static std::expected<void, SNativeInvocationFailure>
        Invoke(NativePublication& publication, const contributions::ContributionBinding& binding,
               contract::ArgumentSequenceView inputs, const SHostEvidence& evidence,
               STrustPolicy trust, SActivationPolicy admission,
               invocation::InvocationOutputWriter& writer,
               invocation::ProtectedEffectAccess* access = nullptr,
               authority::ProtectedOperation* operation = nullptr)
        {
            using invocation::EInvocationPhase;
            using Result = std::expected<void, invocation::SInvocationFailure>;
            const auto profile = access ? UE_CONTRIBUTION_PROTECTED_SCALAR : UE_CONTRIBUTION_SCALAR;
            return publication.InvokeChecked<void>(
                binding, profile, evidence, trust, admission,
                [&](NativePublication::CallState& state) -> Result
                {
                    if (access)
                    {
                        if (!operation || !access->Effects_->CheckBinding(binding))
                            return std::unexpected(invocation::SInvocationFailure{
                                EInvocationPhase::Admission,
                                std::make_error_code(std::errc::permission_denied)});
                        const auto mappings = access->Effects_->Bindings();
                        if (mappings.size() != 1 || &mappings.front().Operation.get() != operation)
                            return std::unexpected(invocation::SInvocationFailure{
                                EInvocationPhase::Admission,
                                std::make_error_code(std::errc::permission_denied)});
                        // Producer admission may have revoked or expired the
                        // explicit scope since M07's initial authority check.
                        if (const auto checked = access->Effects_->CheckAuthority(access->Scope_);
                            !checked)
                            return std::unexpected(invocation::SInvocationFailure{
                                EInvocationPhase::Admission, checked.error()});
                        state.Effect = operation;
                    }
                    const auto value = information::ValueView::Borrow(state);
                    const auto called =
                        access ? NativePublication::CallProtected(value, inputs, *access, writer)
                               : NativePublication::CallScalar(value, inputs, writer);
                    if (!called)
                        return std::unexpected(invocation::SInvocationFailure{
                            EInvocationPhase::Execution, called.error()});
                    return {};
                });
        }
        // Reuse the exact current M07 grant and operation through the public
        // session invocation boundary. No new grant or authority is minted.
        static process::ExternalInvocationResult InvokeExternalProtected(
            process::ExternalSession& session, const contributions::ContributionBinding& binding,
            contract::ArgumentSequenceView inputs, process::SSessionPolicy policy,
            invocation::ProtectedEffectAccess& access, authority::ProtectedOperation* operation,
            process::SInteractionControl control)
        {
            const auto mappings = access.Effects_->Bindings();
            if (!operation || !access.Effects_->CheckBinding(binding) || mappings.size() != 1 ||
                &mappings.front().Operation.get() != operation)
                return std::unexpected(process::SExternalInvocationFailure{
                    {invocation::EInvocationPhase::Admission,
                     std::make_error_code(std::errc::permission_denied)}});
            return session.InvokeProtected(
                binding, inputs, policy, *access.Effects_, access.Scope_,
                {[](const contributions::ContributionBinding& selected,
                    const invocation::ProtectedInvocationEndpoint& endpoint,
                    contract::ArgumentSequenceView, authority::AuthorityScopeView scope,
                    contract::SArgumentValidationPolicy) -> TResult<void>
                 {
                     if (const auto checked = endpoint.Effects().CheckBinding(selected); !checked)
                         return checked;
                     return endpoint.Effects().CheckAuthority(scope);
                 },
                 nullptr,
                 {true}},
                control);
        }
    };
} // namespace ue::extension::detail

namespace ue::host
{
    namespace
    {
        namespace comp = composition;
        using Binding = contributions::ContributionBinding;
        using Inputs = contract::ArgumentSequenceView;
        using ScalarProfile = contract::detail::EScalarProfile;

        const auto Invalid = std::make_error_code(std::errc::invalid_argument);
        const auto Denied = std::make_error_code(std::errc::permission_denied);
        const auto TimedOut = std::make_error_code(std::errc::timed_out);

        ECode ErrorCode(std::error_code error, ECode fallback) noexcept
        {
            if (error == std::errc::timed_out)
                return ECode::DeadlineExceeded;
            if (error == std::errc::permission_denied)
                return ECode::Denied;
            if (error == std::errc::value_too_large || error == std::errc::not_enough_memory)
                return ECode::LimitExceeded;
            if (error == std::errc::operation_not_supported)
                return ECode::Incompatible;
            return fallback;
        }

        const std::uint64_t* Scalar(Inputs inputs) noexcept
        {
            return inputs.size() == 1 && inputs.front().Name == "input"
                       ? inputs.front().Value.NativeView().TryGet<std::uint64_t>()
                       : nullptr;
        }

        // Stable owner for one declared live leaf. All invocation-specific
        // data, including producer admission context, is synchronous.
        class OperationalLeaf final
        {
        public:
            OperationalLeaf(const SLeasedCompositionLeaf& leaf, const SCompositionPlan& plan,
                            const SProfile& profile, extension::NativePublication* publication,
                            SCompositionOutcome& result, SDeadline deadline)
                : Leaf_(leaf), Plan_(plan), Profile_(profile), Publication_(publication),
                  Result_(result), Deadline_(deadline)
            {
            }

            OperationalLeaf(const OperationalLeaf&) = delete;
            OperationalLeaf& operator=(const OperationalLeaf&) = delete;

            TResult<void> Build()
            {
                const auto view = Leaf_.Binding.Contribution();
                const auto state = information::ValueView::Borrow(Self_);
                const auto classified =
                    contract::detail::ClassifyScalarProfile(Leaf_.Binding.RequestedContract());
                if (classified == ScalarProfile::Scalar)
                {
                    auto endpoint = invocation::InvocationEndpoint::Create(view, Call, state);
                    if (!endpoint)
                        return std::unexpected(endpoint.error());
                    Native_.emplace(*endpoint);
                    return {};
                }
                if (classified != ScalarProfile::ProtectedScalar)
                    return std::unexpected(Invalid);
                if (!Profile_.Invocation.Perform || !Profile_.Invocation.Approve)
                    return std::unexpected(Denied);
                const auto& declarations = *Leaf_.Binding.RequestedContract().Declarations();
                const contract::ContractProperty* effect = nullptr;
                const contract::ContractProperty* requirement = nullptr;
                for (const auto& property : declarations.Properties())
                {
                    if (property.Kind() == contract::EContractPropertyKind::Effect)
                    {
                        if (effect)
                            return std::unexpected(Invalid);
                        effect = &property;
                    }
                    if (property.Kind() == contract::EContractPropertyKind::AuthorityRequirement)
                    {
                        if (requirement)
                            return std::unexpected(Invalid);
                        requirement = &property;
                    }
                }
                if (!effect || !requirement)
                    return std::unexpected(Invalid);
                auto operation = BindOperation(declarations, *effect);
                if (!operation)
                    return std::unexpected(operation.error());
                Operation_.emplace(std::move(*operation));
                Requirements_.emplace(std::array{std::cref(*requirement)});
                Mappings_.emplace(
                    std::array{authority::SEffectBinding{std::ref(*Operation_), *Requirements_}});
                auto effects = authority::EffectBindings::Create(view, *Mappings_);
                if (!effects)
                    return std::unexpected(effects.error());
                auto endpoint =
                    invocation::ProtectedInvocationEndpoint::Create(*effects, CallProtected, state);
                if (!endpoint)
                    return std::unexpected(endpoint.error());
                Protected_.emplace(*endpoint);
                return {};
            }

            SExecutionLeaf Step() const
            {
                if (Protected_)
                    return {Leaf_.Selected.Definition,
                            {Leaf_.Selected.Node, Leaf_.Binding,
                             comp::SProtectedSequenceEndpoint{
                                 *Protected_, {}, {AdmitProtected, nullptr, {true}}}}};
                return {Leaf_.Selected.Definition,
                        {Leaf_.Selected.Node, Leaf_.Binding,
                         comp::SNativeSequenceEndpoint{*Native_, {Admit, nullptr, {true}}}}};
            }

        private:
            TResult<authority::ProtectedOperation>
            BindOperation(const contract::ContractDeclarations& declarations,
                          const contract::ContractProperty& effect);

            static OperationalLeaf* From(information::ValueView state) noexcept
            {
                const auto* pointer = state.TryGet<OperationalLeaf*>();
                return pointer ? *pointer : nullptr;
            }

            const SOffer& Offer() const noexcept
            {
                return *Leaf_.Selected.Selected.Offer;
            }

            const SModule& Module() const noexcept
            {
                return *Leaf_.Selected.Selected.Module;
            }

            bool InTime(EPhase phase) const noexcept
            {
                return Result_.Status.CheckDeadline(Deadline_, phase);
            }

            TResult<void> AdmitNode(Inputs inputs) const
            {
                if (!InTime(EPhase::Admission))
                    return std::unexpected(TimedOut);
                const auto* scalar = Scalar(inputs);
                const auto policy = Profile_.Composition;
                if (!scalar || !policy.Node ||
                    !policy.Node(Plan_, Leaf_.Selected.Definition, Leaf_.Selected.Node, Offer(),
                                 *scalar, policy.Context))
                    return std::unexpected(Denied);
                if (!InTime(EPhase::Admission))
                    return std::unexpected(TimedOut);
                return {};
            }

            static TResult<void> Admit(const Binding& binding,
                                       const invocation::InvocationEndpoint& endpoint,
                                       Inputs inputs, contract::SArgumentValidationPolicy)
            {
                if (const auto checked = endpoint.CheckBinding(binding); !checked)
                    return checked;
                const auto* leaf = From(endpoint.State());
                return leaf ? leaf->AdmitNode(inputs) : TResult<void>{std::unexpected(Invalid)};
            }

            static TResult<void>
            AdmitProtected(const Binding& binding,
                           const invocation::ProtectedInvocationEndpoint& endpoint, Inputs inputs,
                           authority::AuthorityScopeView, contract::SArgumentValidationPolicy)
            {
                if (const auto checked = endpoint.Effects().CheckBinding(binding); !checked)
                    return checked;
                const auto* leaf = From(endpoint.State());
                return leaf ? leaf->AdmitNode(inputs) : TResult<void>{std::unexpected(Invalid)};
            }

            struct SProducerCall
            {
                const OperationalLeaf& Leaf;
                std::uint64_t Input;
            };

            static bool Authorize(const extension::ExtensionMetadata& metadata,
                                  void* context) noexcept
            {
                const auto& call = *static_cast<const SProducerCall*>(context);
                const auto& leaf = call.Leaf;
                const auto activation = leaf.Profile_.Admission;
                const auto invocation = leaf.Profile_.Invocation;
                return leaf.InTime(EPhase::Admission) &&
                       leaf.Module().Declaration.Matches(metadata) && activation.Authorize &&
                       activation.Authorize(metadata, activation.Context) &&
                       leaf.InTime(EPhase::Admission) && invocation.Admit &&
                       invocation.Admit(leaf.Offer(), call.Input, invocation.Context) &&
                       leaf.InTime(EPhase::Admission);
            }

            static bool AuthorizeExternal(const process::ExternalProcess& child,
                                          const information::ExtensionId& origin,
                                          const contributions::ContributionDescriptor* contribution,
                                          process::ESessionAdmissionPhase phase,
                                          void* context) noexcept
            {
                const auto& call = *static_cast<const SProducerCall*>(context);
                const auto& leaf = call.Leaf;
                const auto policy = leaf.Leaf_.Selected.Selected.External->Session;
                if (!leaf.InTime(EPhase::Admission) || !policy.Authorize ||
                    !policy.Authorize(child, origin, contribution, phase, policy.Context))
                    return false;
                const auto invocation = leaf.Profile_.Invocation;
                if (phase == process::ESessionAdmissionPhase::Invocation &&
                    (!invocation.Admit ||
                     !invocation.Admit(leaf.Offer(), call.Input, invocation.Context)))
                    return false;
                return leaf.InTime(EPhase::Admission);
            }

            static TResult<void> CheckTarget(OperationalLeaf* const& leaf)
            {
                if (!leaf || !leaf->Profile_.Invocation.Perform)
                    return std::unexpected(Denied);
                return {};
            }

            static TResult<void> Perform(OperationalLeaf*& leaf, const std::uint64_t& input,
                                         std::uint64_t& output)
            {
                if (!leaf || !leaf->InTime(EPhase::Execution))
                    return std::unexpected(TimedOut);
                if (leaf->EffectEntered_)
                    return std::unexpected(Denied);
                leaf->EffectEntered_ = true;
                auto& result = leaf->Result_;
                ++result.EffectsEntered;
                result.Status.ManagedEffect = EEffect::Entered;
                const auto policy = leaf->Profile_.Invocation;
                try
                {
                    const auto performed =
                        policy.Perform(leaf->Offer(), input, output, policy.Context);
                    if (performed)
                    {
                        ++result.EffectsCompleted;
                        result.Status.ManagedEffect = EEffect::Completed;
                    }
                    return performed;
                }
                catch (...)
                {
                    result.Status.ManagedEffect = EEffect::Unknown;
                    throw;
                }
            }

            static TResult<void> Call(information::ValueView state, Inputs inputs,
                                      invocation::InvocationOutputWriter& writer)
            {
                auto* leaf = From(state);
                return leaf ? leaf->Dispatch(inputs, writer, nullptr)
                            : TResult<void>{std::unexpected(Invalid)};
            }

            static TResult<void> CallProtected(information::ValueView state, Inputs inputs,
                                               invocation::ProtectedEffectAccess& access,
                                               invocation::InvocationOutputWriter& writer)
            {
                auto* leaf = From(state);
                return leaf ? leaf->Dispatch(inputs, writer, &access)
                            : TResult<void>{std::unexpected(Invalid)};
            }

            TResult<void> Dispatch(Inputs inputs, invocation::InvocationOutputWriter& writer,
                                   invocation::ProtectedEffectAccess* access)
            {
                if (!InTime(EPhase::Admission))
                    return std::unexpected(TimedOut);
                const auto* scalar = Scalar(inputs);
                if (!scalar)
                    return std::unexpected(Invalid);
                EffectEntered_ = false;
                SProducerCall call{*this, *scalar};
                if (Leaf_.External)
                    return DispatchExternal(inputs, writer, access, call);
                if (!Publication_ || !Leaf_.Lease)
                    return std::unexpected(Invalid);
                const auto result = extension::detail::NativeCompositionAccess::Invoke(
                    *Publication_, Leaf_.Binding, inputs, Module().Evidence, Profile_.Trust,
                    {Authorize, &call}, writer, access, Operation_ ? &*Operation_ : nullptr);
                if (result || result.error().ProducerCalled)
                {
                    ++Result_.ProducerCalls;
                    Result_.Status.ProducerCalled = true;
                }
                if (!result)
                {
                    const auto& failure = result.error();
                    const auto code =
                        !failure.ProducerCalled
                            ? ErrorCode(failure.Failure.Error, ECode::Denied)
                            : ErrorCode(failure.Failure.Error, ECode::InvocationFailed);
                    const bool invalidOutput = failure.ProducerCalled && !failure.HostException &&
                                               failure.Status == UE_ABI_OK &&
                                               failure.Failure.Error == std::errc::protocol_error;
                    Result_.Status.Fail(invalidOutput ? ECode::InvalidOutput : code,
                                        invalidOutput            ? EPhase::Validation
                                        : failure.ProducerCalled ? EPhase::Execution
                                                                 : EPhase::Admission);
                    return std::unexpected(failure.Failure.Error);
                }
                if (!InTime(EPhase::Validation))
                    return std::unexpected(TimedOut);
                return {};
            }

            TResult<void> DispatchExternal(Inputs inputs,
                                           invocation::InvocationOutputWriter& writer,
                                           invocation::ProtectedEffectAccess* access,
                                           SProducerCall& call)
            {
                const process::SSessionPolicy policy{AuthorizeExternal, &call};
                const process::SInteractionControl control{{}, Deadline_.End};
                const auto result =
                    access
                        ? extension::detail::NativeCompositionAccess::InvokeExternalProtected(
                              *Leaf_.External, Leaf_.Binding, inputs, policy, *access,
                              Operation_ ? &*Operation_ : nullptr, control)
                        : Leaf_.External->Invoke(Leaf_.Binding, inputs, policy,
                                                 {[](const Binding& binding,
                                                     const invocation::InvocationEndpoint& endpoint,
                                                     Inputs, contract::SArgumentValidationPolicy)
                                                  { return endpoint.CheckBinding(binding); },
                                                  nullptr,
                                                  {true}},
                                                 control);
                ObserveExternal(Result_.Status, result);
                if (!result)
                    return std::unexpected(result.error().Failure.Error);
                if (!InTime(EPhase::Validation))
                    return std::unexpected(TimedOut);

                // Copy only the exact validated scalar while the live owner and
                // its canonical contract are still held by the visitor.
                const auto* output = result->Find("output");
                const auto* scalar =
                    output ? output->Value.NativeView().TryGet<std::uint64_t>() : nullptr;
                if (!scalar)
                    return std::unexpected(Invalid);
                const auto& representation = *Leaf_.Binding.RequestedContract()
                                                  .Signature()
                                                  .Outputs()
                                                  .front()
                                                  .Representation();
                auto value = information::SemanticValue::Bind(
                    representation, information::Value::Make<std::uint64_t>(*scalar));
                if (!value)
                    return std::unexpected(value.error());
                return writer.Add("output", std::move(*value));
            }

            const SLeasedCompositionLeaf& Leaf_;
            const SCompositionPlan& Plan_;
            const SProfile& Profile_;
            extension::NativePublication* Publication_;
            SCompositionOutcome& Result_;
            SDeadline Deadline_;
            OperationalLeaf* Self_ = this;
            bool EffectEntered_ = false;
            std::optional<authority::ProtectedOperation> Operation_;
            std::optional<std::array<std::reference_wrapper<const contract::ContractProperty>, 1>>
                Requirements_;
            std::optional<std::array<authority::SEffectBinding, 1>> Mappings_;
            std::optional<invocation::InvocationEndpoint> Native_;
            std::optional<invocation::ProtectedInvocationEndpoint> Protected_;
        };

        // Instantiate the constrained factory after both callbacks are defined.
        TResult<authority::ProtectedOperation>
        OperationalLeaf::BindOperation(const contract::ContractDeclarations& declarations,
                                       const contract::ContractProperty& effect)
        {
            return authority::ProtectedOperation::Create<OperationalLeaf*, std::uint64_t,
                                                         std::uint64_t, CheckTarget, Perform>(
                std::cref(declarations), std::cref(effect),
                information::Value::Make<OperationalLeaf*>(this));
        }

        TResult<void> AdmitSequence(const comp::CompositionDefinition& definition, Inputs)
        {
            return definition.HasValue() ? TResult<void>{}
                                         : TResult<void>{std::unexpected(Invalid)};
        }

        TResult<void> AdmitControl(contract::ContractView view, Inputs)
        {
            return view.CheckAssociations();
        }

        TResult<void> AdmitComposed(const Binding& binding, const comp::SComposedEndpoint& endpoint,
                                    Inputs, contract::SArgumentValidationPolicy)
        {
            if (&binding.Contribution().Descriptor() != &endpoint.Contribution.Descriptor())
                return std::unexpected(Denied);
            return binding.CheckAssociations();
        }

        constexpr SCompositionPolicies Policies{{AdmitSequence, nullptr, {true}},
                                                {AdmitControl, nullptr, {true}},
                                                {AdmitComposed, nullptr, {true}}};
    } // namespace

    class CompositionRun final
    {
    public:
        CompositionRun(Environment& owner, const SProfile& profile, const SCompositionPlan& plan,
                       const SCompositionRequest& request, SDeadline deadline,
                       EOutcomeSchema schema)
            : Owner_(owner), Profile_(profile), Plan_(plan), Request_(request), Deadline_(deadline),
              Schema_(schema)
        {
        }

        SCompositionOutcome Run()
        {
            if (!Result_.Status.CheckDeadline(Deadline_, EPhase::Request))
                return Result_;
            if (Owner_.State_ != EEnvironmentState::Running)
                return Refuse(ECode::Denied, EPhase::Admission);
            // Preserve schema-1 semantics until explicit transport-aware execution.
            if (!Profile_.External.empty() && Schema_ != EOutcomeSchema::Transport)
                return Refuse(ECode::Incompatible, EPhase::Selection);
            if (Request_.Plan != Plan_.Id ||
                !information::VersionsEqual(Request_.PlanVersion, Plan_.Version))
                return Refuse(ECode::InvalidRequest, EPhase::Request);
            auto selection = SelectCompositionPlan(Profile_, Plan_,
                                                   Owner_.Config_.MaxContributions(), &Deadline_);
            if (!selection)
                return Refuse(selection.error(), EPhase::Selection);
            Selection_ = std::move(*selection);
            auto structure = CompileCompositionStructure(Plan_, Selection_, &Deadline_);
            if (!structure)
                return Refuse(ErrorCode(structure.error(), ECode::Incompatible), EPhase::Selection);
            Structure_ = std::move(*structure);
            Result_.StructurallyValid = true;
            const auto policy = Profile_.Composition;
            if (!policy.Plan || !policy.Node || !Profile_.Invocation.Admit)
                return Refuse(ECode::Denied, EPhase::Admission);
            for (const auto& leaf : Selection_.Leaves)
                if (contract::detail::ClassifyScalarProfile(leaf.Selected.Offer->Contract) ==
                        ScalarProfile::ProtectedScalar &&
                    (!Profile_.Invocation.Approve || !Profile_.Invocation.Perform))
                    return Refuse(ECode::Denied, EPhase::Admission);
            const auto value = information::SemanticValueView::Bind(
                *Selection_.Representation, information::ValueView::Borrow(Request_.Input));
            if (!value || !value->Validate())
                return Refuse(ECode::InvalidRequest, EPhase::Admission);
            {
                Owner_.State_ = EEnvironmentState::Invoking;
                const Environment::SCallCleanup restore{Owner_};
                if (!Result_.Status.CheckDeadline(Deadline_, EPhase::Admission))
                    return Result_;
                if (!policy.Plan(Plan_, Request_.Input, policy.Context))
                    return Refuse(ECode::Denied, EPhase::Admission);
            }
            if (!Result_.Status.CheckDeadline(Deadline_, EPhase::Admission))
                return Result_;
            const auto mode = Schema_ == EOutcomeSchema::Transport ? EDiscoveryMode::IncludeExternal
                                                                   : EDiscoveryMode::NativeOnly;
            const auto report = Discovery::Run(Owner_, Profile_, Visit, this, &Deadline_, mode);
            auto& status = Result_.Status;
            status.NativeCodeMayHaveRun = report.NativeCodeMayHaveRun;
            status.ExternalCodeMayHaveRun = report.ExternalCodeMayHaveRun;
            status.ExternalCleanupUnconfirmed = report.ExternalCleanupUnconfirmed;
            status.DeadlineExpired |= report.DeadlineExpired;
            if (report.Failure != EDiscoveryError::None)
                status.Fail(DiscoveryCode(report.Failure), EPhase::Activation);
            if (report.Cleanup || report.UnconfirmedActivationCleanup ||
                report.ExternalCleanupUnconfirmed)
            {
                status.Cleanup = ECleanup::Unconfirmed;
                status.Fail(ECode::CleanupFailed, EPhase::Cleanup);
            }
            else if (report.NativeCodeMayHaveRun || report.ExternalCodeMayHaveRun)
                status.Cleanup = ECleanup::Complete;
            if (Schema_ == EOutcomeSchema::Transport)
                status.CheckDeadline(Deadline_, EPhase::Cleanup);
            if (status.Code == ECode::Ok && !status.Output)
                status.Fail(ECode::InternalError, EPhase::Validation);
            return Result_;
        }

    private:
        SCompositionOutcome Refuse(ECode code, EPhase phase) noexcept
        {
            Result_.Status.Fail(code, phase);
            return Result_;
        }

        static bool Visit(Discovery& session, void* context)
        {
            auto& call = *static_cast<CompositionRun*>(context);
            if (session.Busy_ || &session.Profile_ != &call.Profile_ ||
                call.Owner_.State_ != EEnvironmentState::Discovering)
                return false;
            try
            {
                auto leases = AcquireCompositionLeases(session, call.Selection_, &call.Deadline_);
                if (!leases)
                {
                    call.Result_.Status.Fail(ErrorCode(leases.error(), ECode::Incompatible),
                                             EPhase::Admission);
                    return true;
                }
                session.Busy_ = true;
                call.Owner_.State_ = EEnvironmentState::Invoking;
                const Environment::SCallCleanup restore{call.Owner_,
                                                        EEnvironmentState::Discovering};
                call.Dispatch(session.Publication_ ? &*session.Publication_ : nullptr, *leases);
            }
            catch (const std::bad_alloc&)
            {
                call.Result_.Status.Fail(ECode::LimitExceeded, EPhase::Admission);
            }
            catch (...)
            {
                call.Result_.Status.Fail(ECode::InternalError, EPhase::Execution);
            }
            call.Result_.Status.CheckDeadline(call.Deadline_, EPhase::Validation);
            return true;
        }

        void Dispatch(extension::NativePublication* publication, const CompositionLeases& leases)
        {
            std::vector<std::unique_ptr<OperationalLeaf>> owners;
            std::vector<SExecutionLeaf> steps;
            owners.reserve(leases.size());
            steps.reserve(leases.size());
            for (const auto& lease : leases)
            {
                if (!Result_.Status.CheckDeadline(Deadline_, EPhase::Admission))
                    return;
                auto owner = std::make_unique<OperationalLeaf>(*lease, Plan_, Profile_, publication,
                                                               Result_, Deadline_);
                if (const auto built = owner->Build(); !built)
                {
                    Result_.Status.Fail(ErrorCode(built.error(), ECode::Incompatible),
                                        EPhase::Admission);
                    return;
                }
                steps.push_back(owner->Step());
                owners.push_back(std::move(owner));
            }
            const auto executable = CompileExecutableComposition(Plan_, *Structure_, Selection_,
                                                                 steps, Policies, &Deadline_);
            if (!executable)
            {
                Result_.Status.Fail(ErrorCode(executable.error(), ECode::Incompatible),
                                    EPhase::Admission);
                return;
            }
            const auto scopes = IssueCompositionScopes(Plan_, Selection_, steps, **executable,
                                                       Profile_.Invocation, Deadline_);
            if (!scopes)
            {
                Result_.Status.Fail(ErrorCode(scopes.error(), ECode::Denied), EPhase::Admission);
                return;
            }
            Owner_.ActiveCompositionScopes_ = scopes->get();
            const Environment::SCallCleanup revoke{Owner_, EEnvironmentState::Invoking};
            const auto input = information::SemanticValueView::Bind(
                *Selection_.Representation, information::ValueView::Borrow(Request_.Input));
            if (!input)
            {
                Result_.Status.Fail(ECode::InvalidRequest, EPhase::Admission);
                return;
            }
            const std::array inputs{contract::SNamedArgument{"input", *input}};
            const auto result =
                (*executable)
                    ->Execute(inputs, (*scopes)->Views(), {{}, Deadline_.End},
                              &Result_.CompletedLeaves, &Result_.CompletedIterations);
            if (!result)
            {
                const auto& failure = result.error();
                Result_.CompletedInvocations = failure.CompletedInvocations;
                Result_.FailurePathSize = std::min(failure.Path.size(), Result_.FailurePath.size());
                std::copy_n(failure.Path.begin(), Result_.FailurePathSize,
                            Result_.FailurePath.begin());
                const auto append = [&](std::size_t node)
                {
                    if (Result_.FailurePathSize < Result_.FailurePath.size())
                        Result_.FailurePath[Result_.FailurePathSize++] = node;
                };
                if (const auto* sequence = std::get_if<comp::SSequenceFailure>(&failure.Child))
                {
                    if (sequence->Node != comp::NoNode)
                        append(sequence->Node);
                }
                else if (const auto* control = std::get_if<comp::SControlFailure>(&failure.Child))
                {
                    using enum comp::EControlPhase;
                    if (control->Phase == Predicate)
                        append(0);
                    else if (control->Phase == Body ||
                             (control->Phase == Branch && control->Branch.value_or(false)))
                        append(1);
                    else if (control->Phase == Finalizer || control->Phase == Branch)
                        append(2);
                    if (control->Child && control->Child->Node != comp::NoNode)
                        append(control->Child->Node);
                }
                ECode code = ErrorCode(failure.Error, ECode::InvocationFailed);
                EPhase phase = EPhase::Execution;
                const auto classifySequence = [&](const comp::SSequenceFailure& sequence)
                {
                    if (sequence.Invocation)
                    {
                        using enum invocation::EInvocationPhase;
                        switch (sequence.Invocation->Phase)
                        {
                        case Admission:
                        case MandatoryProperties:
                            code = ErrorCode(failure.Error, ECode::Denied);
                            phase = EPhase::Admission;
                            break;
                        case BeforeExecution:
                            code = ErrorCode(failure.Error, ECode::InvalidRequest);
                            phase = EPhase::Admission;
                            break;
                        case OutputConstruction:
                        case AfterExecution:
                            code = ErrorCode(failure.Error, ECode::InvalidOutput);
                            phase = EPhase::Validation;
                            break;
                        case Execution:
                            break;
                        }
                    }
                    else if (sequence.Phase == comp::ESequencePhase::AfterExecution)
                    {
                        code = ErrorCode(failure.Error, ECode::InvalidOutput);
                        phase = EPhase::Validation;
                    }
                    else if (sequence.Phase == comp::ESequencePhase::Admission ||
                             sequence.Phase == comp::ESequencePhase::MandatoryProperties ||
                             sequence.Phase == comp::ESequencePhase::BeforeExecution)
                    {
                        code = ErrorCode(failure.Error, ECode::Denied);
                        phase = EPhase::Admission;
                    }
                };
                if (const auto* sequence = std::get_if<comp::SSequenceFailure>(&failure.Child))
                    classifySequence(*sequence);
                else if (const auto* control = std::get_if<comp::SControlFailure>(&failure.Child))
                {
                    if (control->Child)
                        classifySequence(*control->Child);
                    else if (control->Phase == comp::EControlPhase::AfterExecution)
                    {
                        code = ErrorCode(failure.Error, ECode::InvalidOutput);
                        phase = EPhase::Validation;
                    }
                }
                else if (failure.Phase == comp::ERecursivePhase::AfterExecution)
                {
                    code = ErrorCode(failure.Error, ECode::InvalidOutput);
                    phase = EPhase::Validation;
                }
                Result_.Status.Fail(code, phase);
                return;
            }
            Result_.CompletedInvocations = result->CompletedInvocations();
            const auto outputs = result->Arguments();
            const auto* scalar = outputs.size() == 1 && outputs.front().Name == "output"
                                     ? outputs.front().Value.NativeView().TryGet<std::uint64_t>()
                                     : nullptr;
            if (!scalar)
                Result_.Status.Fail(ECode::InvalidOutput, EPhase::Validation);
            else if (Result_.Status.CheckDeadline(Deadline_, EPhase::Validation))
                Result_.Status.Output = *scalar;
        }

        Environment& Owner_;
        const SProfile& Profile_;
        const SCompositionPlan& Plan_;
        const SCompositionRequest& Request_;
        SDeadline Deadline_;
        EOutcomeSchema Schema_;
        SPlanSelection Selection_;
        std::unique_ptr<SCompiledStructure> Structure_;
        SCompositionOutcome Result_;
    };

    SCompositionOutcome ValidateComposition(const SProfile& profile, const SCompositionPlan& plan,
                                            std::size_t maxContributions) noexcept
    {
        SCompositionOutcome result;
        const auto selection = SelectCompositionPlan(profile, plan, maxContributions);
        if (!selection)
            result.Status.Fail(selection.error(), EPhase::Selection);
        else
        {
            const auto compiled = CompileCompositionStructure(plan, *selection);
            if (!compiled)
                result.Status.Fail(ErrorCode(compiled.error(), ECode::Incompatible),
                                   EPhase::Selection);
            else
                result.StructurallyValid = true;
        }
        return result;
    }

    SCompositionOutcome ComposeRequest(Environment& environment, const SProfile& profile,
                                       const SCompositionPlan& plan,
                                       const SCompositionRequest& request, SDeadline deadline,
                                       EOutcomeSchema schema) noexcept
    {
        try
        {
            return CompositionRun{environment, profile, plan, request, deadline, schema}.Run();
        }
        catch (const std::bad_alloc&)
        {
            return {{ECode::LimitExceeded, EPhase::Selection}};
        }
        catch (...)
        {
            return {{ECode::InternalError, EPhase::Selection}};
        }
    }
} // namespace ue::host
