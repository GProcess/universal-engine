#pragma once

#include <ue/abi/Contribution.h>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/extension/Activation.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace ue::extension
{
    static_assert(sizeof(ue_contribution_query_result) == UE_CONTRIBUTION_QUERY_V1_SIZE);
    static_assert(sizeof(ue_contribution_description) == UE_CONTRIBUTION_DESCRIPTION_V1_SIZE);
    static_assert(std::is_standard_layout_v<ue_contribution_description>);
    static_assert(sizeof(std::uint64_t) == UE_CONTRIBUTION_SCALAR_SIZE);

    enum class EPublicationPhase
    {
        Admission,
        Query,
        Description,
        Validation,
        Commit
    };

    struct SPublicationFailure
    {
        EPublicationPhase Phase;
        std::error_code Error;
        bool Attempted = false;
        ue_abi_status Status = UE_ABI_OK;
    };

    struct SNativeInvocationFailure
    {
        invocation::SInvocationFailure Failure;
        bool ProducerCalled = false;
        ue_abi_status Status = UE_ABI_OK;
        bool HostException = false;
    };

    using NativeInvocationResult =
        std::expected<invocation::InvocationOutputs, SNativeInvocationFailure>;

    inline constexpr std::size_t MaxNativeContributionLeases = 4096;

    // Owns the descriptor allocation and pins the exact activation slot.
    // Views derived from a lease are borrowed until that lease is destroyed.
    // The host's canonical contract/representation definitions remain borrowed.
    class ContributionLease final
    {
    public:
        ContributionLease(const ContributionLease&) = delete;
        ContributionLease& operator=(const ContributionLease&) = delete;
        ContributionLease(ContributionLease&&) noexcept = default;
        ContributionLease& operator=(ContributionLease&&) = delete;

        [[nodiscard]] std::optional<contributions::ContributionView> View() const& noexcept
        {
            return Owner_ ? std::optional{View_} : std::nullopt;
        }
        std::optional<contributions::ContributionView> View() const&& = delete;

    private:
        friend class NativePublication;
        ContributionLease(std::shared_ptr<const unsigned char> pin,
                          std::shared_ptr<const void> owner,
                          contributions::ContributionView view) noexcept
            : Pin_(std::move(pin)), Owner_(std::move(owner)), View_(view)
        {
        }

        // Release descriptor ownership before dropping the instance pin.
        std::shared_ptr<const unsigned char> Pin_;
        std::shared_ptr<const void> Owner_;
        contributions::ContributionView View_;
    };

    // Explicit, nonmovable owner of one scoped publication catalog. The activation
    // coordinator and host canonical contract definitions must outlive this owner
    // and all borrowers. External synchronization is required for catalog reads.
    // Owner construction/destruction and catalog reads are externally serialized
    // against all coordinator operations. No native calls from destruction.
    class NativePublication final
    {
    public:
        explicit NativePublication(ActivationCoordinator& coordinator) : Coordinator_(coordinator)
        {
            Next_ = Coordinator_.Publications_;
            Coordinator_.Publications_ = this;
        }

        ~NativePublication()
        {
            auto** link = &Coordinator_.Publications_;
            while (*link != this)
                link = &(*link)->Next_;
            *link = Next_;
        }

        NativePublication(const NativePublication&) = delete;
        NativePublication& operator=(const NativePublication&) = delete;
        NativePublication(NativePublication&&) = delete;
        NativePublication& operator=(NativePublication&&) = delete;

        // Mutation invalidates enumeration spans, not existing descriptors.
        // Legacy untracked access permanently disqualifies physical release.
        [[nodiscard]] std::span<const contributions::SContributionRegistration>
        Entries() const& noexcept
        {
            const auto entries = Catalog_->Entries();
            MarkUntracked(entries);
            return entries;
        }
        std::span<const contributions::SContributionRegistration> Entries() const&& = delete;

        [[nodiscard]] TResult<std::vector<contributions::SContributionRegistration>>
        Discover(const contributions::SContributionQuery& query = {}) const
        {
            auto matches = Catalog_->Discover(query);
            if (matches)
                MarkUntracked(*matches);
            return matches;
        }

        // Observational count does not expose a borrowed descriptor.
        [[nodiscard]] std::size_t Count() const noexcept
        {
            return Catalog_->Entries().size();
        }

        [[nodiscard]] TResult<ContributionLease> Acquire(const information::ContributionId& id,
                                                         SVersion version)
        {
            const ActivationCoordinator::BusyScope guard{Coordinator_.Busy_};
            if (!guard.Acquired)
                return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
            const auto registration = Catalog_->Find(id, version);
            if (!registration)
                return std::unexpected(registration.error());
            for (const auto& entry : Entries_)
            {
                if (&entry->Descriptor != &registration->Contribution.Descriptor())
                    continue;
                if (!Active(entry->Index))
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                auto& pin = Coordinator_.Slots_[entry->Index].LeaseAnchor;
                try
                {
                    if (!pin)
                        pin = std::make_shared<const unsigned char>(static_cast<unsigned char>(0));
                    if (pin.use_count() > static_cast<long>(MaxNativeContributionLeases))
                        return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
                    return ContributionLease{pin, entry, registration->Contribution};
                }
                catch (const std::bad_alloc&)
                {
                    return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
                }
            }
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        // The host supplies stable canonical contracts, not producer pointers.
        // Match exact identity/version and a supported representation profile.
        // Nothing becomes observable until the entire batch has been validated.
        [[nodiscard]] std::expected<void, SPublicationFailure>
        Publish(std::size_t index, std::span<const contract::ContractView> contracts,
                const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy policy)
        {
            const ActivationCoordinator::BusyScope guard{Coordinator_.Busy_};
            auto phase = EPublicationPhase::Admission;
            bool attempted = false;
            ue_abi_status status = UE_ABI_OK;
            const auto fail = [&](std::error_code error)
            { return std::unexpected(SPublicationFailure{phase, error, attempted, status}); };
            if (!guard.Acquired)
                return fail(std::make_error_code(std::errc::device_or_resource_busy));
            auto* module = Active(index);
            if (!module || Published_[index])
                return fail(make_error_code(EErrorCode::InvalidState));

            try
            {
                if (const auto admitted = Admit(*module, evidence, trust, policy); !admitted)
                    return fail(admitted.error());

                phase = EPublicationPhase::Query;
                attempted = true; // Symbol resolution can execute a native resolver.
                const auto query = detail::ActivationSymbol<ue_contribution_query_fn>(
                    module->Module_, "ue_extension_contribution_query");
                const auto describe = detail::ActivationSymbol<ue_contribution_describe_fn>(
                    module->Module_, "ue_extension_contribution_describe");
                const auto invoke = detail::ActivationSymbol<ue_contribution_invoke_fn>(
                    module->Module_, "ue_extension_contribution_invoke");
                if (!query || !describe || !invoke)
                    return fail(std::make_error_code(std::errc::operation_not_supported));

                auto* retained = module->Retained_;
                ue_contribution_query_result result{};
                status = query(retained->Instance, UE_CONTRIBUTION_ABI_MAJOR,
                               UE_CONTRIBUTION_ABI_MINOR, UE_CONTRIBUTION_QUERY_V1_SIZE, &result);
                if (status != UE_ABI_OK)
                    return fail(StatusError(status));
                if (result.struct_size != UE_CONTRIBUTION_QUERY_V1_SIZE ||
                    result.abi_major != UE_CONTRIBUTION_ABI_MAJOR ||
                    result.abi_minor != UE_CONTRIBUTION_ABI_MINOR || result.count == 0 ||
                    result.count > UE_CONTRIBUTION_MAX_COUNT ||
                    result.count > MaxEntries - Entries_.size())
                    return fail(std::make_error_code(std::errc::protocol_error));

                phase = EPublicationPhase::Validation;
                auto catalog = std::make_unique<contributions::ContributionCatalog>();
                for (const auto& entry : Catalog_->Entries())
                {
                    if (const auto registered =
                            catalog->Register(entry.Contribution, entry.Availability);
                        !registered)
                        return fail(registered.error());
                }
                std::vector<std::shared_ptr<Entry>> staged;
                staged.reserve(result.count);
                for (std::uint32_t ordinal = 0; ordinal < result.count; ++ordinal)
                {
                    phase = EPublicationPhase::Description;
                    ue_contribution_description description{};
                    status = describe(retained->Instance, ordinal,
                                      UE_CONTRIBUTION_DESCRIPTION_V1_SIZE, &description);
                    if (status != UE_ABI_OK)
                        return fail(StatusError(status));
                    phase = EPublicationPhase::Validation;
                    if (description.struct_size != UE_CONTRIBUTION_DESCRIPTION_V1_SIZE)
                        return fail(std::make_error_code(std::errc::protocol_error));

                    auto id = information::ContributionId::Parse(Text(description.id));
                    auto kind = information::ContributionKindId::Parse(Text(description.kind));
                    auto contractId = information::ContractId::Parse(Text(description.contract_id));
                    if (!id || !kind || !contractId)
                        return fail(std::make_error_code(std::errc::invalid_argument));

                    const SVersion version{description.contract_major, description.contract_minor,
                                           description.contract_patch};
                    std::optional<contract::ContractView> match;
                    for (auto offered : contracts)
                    {
                        if (const auto checked = offered.CheckAssociations(); !checked)
                            return fail(checked.error());
                        const auto& descriptor = offered.Signature().Descriptor();
                        if (descriptor.Id() != *contractId ||
                            !information::VersionsEqual(descriptor.Version(), version))
                            continue;
                        if (match)
                            return fail(make_error_code(EErrorCode::Ambiguous));
                        match = offered;
                    }
                    if (!match)
                        return fail(make_error_code(EErrorCode::NotFound));
                    if (!Supports(*match, description.profile))
                        return fail(std::make_error_code(std::errc::operation_not_supported));

                    auto descriptor = contributions::ContributionDescriptor::Create(
                        std::move(*id),
                        {description.version_major, description.version_minor,
                         description.version_patch},
                        std::move(*kind), module->Metadata().Id());
                    if (!descriptor)
                        return fail(descriptor.error());
                    auto entry =
                        std::make_shared<Entry>(std::move(*descriptor), *match, index, ordinal,
                                                description.profile, retained, invoke);
                    const auto view = contributions::ContributionView::Create(
                        std::cref(entry->Descriptor), entry->Contract);
                    if (!view)
                        return fail(view.error());
                    if (const auto registered = catalog->Register(
                            *view, contributions::EContributionAvailability::Available);
                        !registered)
                        return fail(registered.error());
                    staged.push_back(std::move(entry));
                }

                phase = EPublicationPhase::Commit;
                Entries_.reserve(Entries_.size() + staged.size());
                for (auto& entry : staged)
                    Entries_.push_back(std::move(entry));
                Catalog_.swap(catalog);
                Published_[index] = true;
                return {};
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

        [[nodiscard]] NativeInvocationResult
        Invoke(const contributions::ContributionBinding& binding,
               contract::ArgumentSequenceView inputs, const SHostEvidence& evidence,
               STrustPolicy trust, SActivationPolicy admission,
               invocation::SInvocationPolicy policy = {})
        {
            return InvokeChecked(
                binding, UE_CONTRIBUTION_SCALAR, evidence, trust, admission,
                [&](CallState& state) -> invocation::InvocationResult
                {
                    const auto endpoint = invocation::InvocationEndpoint::Create(
                        binding.Contribution(), &CallScalar, information::ValueView::Borrow(state));
                    if (!endpoint)
                        return std::unexpected(invocation::SInvocationFailure{
                            invocation::EInvocationPhase::Admission, endpoint.error()});
                    return invocation::Invoke(binding, *endpoint, inputs, policy);
                });
        }

        [[nodiscard]] NativeInvocationResult
        InvokeProtected(const contributions::ContributionBinding& binding,
                        contract::ArgumentSequenceView inputs, const SHostEvidence& evidence,
                        STrustPolicy trust, SActivationPolicy admission,
                        authority::EffectBindings effects, authority::AuthorityScopeView scope,
                        invocation::SProtectedInvocationPolicy policy = {})
        {
            return InvokeChecked(
                binding, UE_CONTRIBUTION_PROTECTED_SCALAR, evidence, trust, admission,
                [&](CallState& state) -> invocation::InvocationResult
                {
                    if (effects.Bindings().size() != 1)
                        return std::unexpected(invocation::SInvocationFailure{
                            invocation::EInvocationPhase::Admission,
                            std::make_error_code(std::errc::operation_not_supported)});
                    state.Effect = &effects.Bindings().front().Operation.get();
                    std::uint64_t request = 0;
                    std::uint64_t response = 0;
                    if (const auto checked = state.Effect->CheckRequest(
                            information::ValueView::Borrow(request),
                            information::MutableValueView::Borrow(response));
                        !checked)
                        return std::unexpected(invocation::SInvocationFailure{
                            invocation::EInvocationPhase::Admission, checked.error()});
                    const auto endpoint = invocation::ProtectedInvocationEndpoint::Create(
                        effects, &CallProtected, information::ValueView::Borrow(state));
                    if (!endpoint)
                        return std::unexpected(invocation::SInvocationFailure{
                            invocation::EInvocationPhase::Admission, endpoint.error()});
                    return invocation::InvokeProtected(binding, *endpoint, inputs, scope, policy);
                });
        }

    private:
        friend class NativeLifetime;
        friend class NativeReplacement;
        static constexpr std::size_t MaxEntries = 1024;

        struct Entry
        {
            Entry(contributions::ContributionDescriptor descriptor, contract::ContractView contract,
                  std::size_t index, std::uint32_t ordinal, std::uint32_t profile,
                  detail::SRetainedNativeAttempt* retained, ue_contribution_invoke_fn invoke)
                : Descriptor(std::move(descriptor)), Contract(contract), Index(index),
                  Ordinal(ordinal), Profile(profile), Retained(retained), Invoke(invoke)
            {
            }
            contributions::ContributionDescriptor Descriptor;
            contract::ContractView Contract;
            std::size_t Index;
            std::uint32_t Ordinal;
            std::uint32_t Profile;
            detail::SRetainedNativeAttempt* Retained;
            ue_contribution_invoke_fn Invoke;
        };

        void MarkUntracked(
            std::span<const contributions::SContributionRegistration> registrations) const noexcept
        {
            for (const auto& registration : registrations)
                for (const auto& entry : Entries_)
                    if (&entry->Descriptor == &registration.Contribution.Descriptor())
                    {
                        Coordinator_.Slots_[entry->Index].UntrackedBorrow.store(
                            true, std::memory_order_relaxed);
                        break;
                    }
        }

        // Stage a replacement catalog without changing any observable view.
        [[nodiscard]] TResult<std::unique_ptr<contributions::ContributionCatalog>>
        Without(std::size_t index) const
        {
            auto catalog = std::make_unique<contributions::ContributionCatalog>();
            for (const auto& registration : Catalog_->Entries())
            {
                const auto* descriptor = &registration.Contribution.Descriptor();
                const auto found =
                    std::find_if(Entries_.begin(), Entries_.end(), [descriptor](const auto& entry)
                                 { return &entry->Descriptor == descriptor; });
                if (found == Entries_.end())
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                if ((*found)->Index == index)
                    continue;
                if (const auto registered =
                        catalog->Register(registration.Contribution, registration.Availability);
                    !registered)
                    return std::unexpected(registered.error());
            }
            return catalog;
        }

        struct CallState
        {
            const Entry& Contribution;
            const information::NativeRepresentation& Output;
            authority::ProtectedOperation* Effect = nullptr;
            mutable bool Called = false;
            mutable ue_abi_status Status = UE_ABI_OK;
        };

        struct EffectContext
        {
            invocation::ProtectedEffectAccess& Access;
            authority::ProtectedOperation& Operation;
            std::error_code Failure;
        };

        [[nodiscard]] LoadedNativeModule* Active(std::size_t index) noexcept
        {
            if (index >= Coordinator_.Slots_.size() ||
                Coordinator_.State(index) != EActivationState::Active)
                return nullptr;
            auto& slot = Coordinator_.Slots_[index];
            if (!slot.Module || !slot.Module->Retained_ ||
                slot.Module->Retained_->Module != slot.Module->Module_ ||
                !slot.Module->Retained_->Instance)
                return nullptr;
            for (const auto& relation : Coordinator_.Loader_.Plan_.Relations())
                if (relation.Source == index &&
                    Coordinator_.State(relation.Target) != EActivationState::Active)
                    return nullptr;
            return &*slot.Module;
        }

        [[nodiscard]] static TResult<void> Admit(const LoadedNativeModule& module,
                                                 const SHostEvidence& evidence, STrustPolicy trust,
                                                 SActivationPolicy policy) noexcept
        {
            auto candidate = module.Metadata().Clone();
            if (!candidate)
                return std::unexpected(candidate.error() == EMetadataError::ResourceExhausted
                                           ? std::make_error_code(std::errc::not_enough_memory)
                                           : make_error_code(EErrorCode::InvalidState));
            if (!TrustAssessment::Evaluate(std::move(*candidate), evidence, trust).IsApproved() ||
                !policy.Authorize || !policy.Authorize(module.Metadata(), policy.Context))
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            return {};
        }

        template <std::size_t Size>
        [[nodiscard]] static std::string_view Text(const char (&value)[Size]) noexcept
        {
            const auto* end = std::find(value, value + Size, '\0');
            if (end == value + Size ||
                !std::all_of(end, value + Size, [](char c) { return c == 0; }))
                return {};
            return {value, static_cast<std::size_t>(end - value)};
        }

        [[nodiscard]] static bool Supports(contract::ContractView view,
                                           std::uint32_t profile) noexcept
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
            return (profile == UE_CONTRIBUTION_SCALAR && effects == 0 && requirements == 0) ||
                   (profile == UE_CONTRIBUTION_PROTECTED_SCALAR && effects == 1 &&
                    requirements > 0);
        }

        [[nodiscard]] static std::error_code StatusError(ue_abi_status status) noexcept
        {
            switch (status)
            {
            case UE_ABI_INVALID_ARGUMENT:
                return std::make_error_code(std::errc::invalid_argument);
            case UE_ABI_RESOURCE_EXHAUSTED:
                return std::make_error_code(std::errc::not_enough_memory);
            case UE_ABI_INTERNAL_ERROR:
                return std::make_error_code(std::errc::io_error);
            default:
                return std::make_error_code(std::errc::protocol_error);
            }
        }

        static ue_abi_status UE_ABI_CALL PerformEffect(void* context, std::uint32_t ordinal,
                                                       std::uint64_t request,
                                                       std::uint32_t capacity,
                                                       std::uint64_t* response) noexcept
        {
            if (!context)
                return UE_ABI_INVALID_ARGUMENT;
            auto& effect = *static_cast<EffectContext*>(context);
            if (effect.Failure)
                return UE_ABI_INTERNAL_ERROR;
            if (ordinal != 0 || !response || capacity < UE_CONTRIBUTION_SCALAR_SIZE)
            {
                effect.Failure = std::make_error_code(std::errc::invalid_argument);
                return UE_ABI_INVALID_ARGUMENT;
            }
            try
            {
                std::uint64_t output = 0;
                const auto performed =
                    effect.Access.Perform(effect.Operation, information::ValueView::Borrow(request),
                                          information::MutableValueView::Borrow(output));
                if (!performed)
                {
                    effect.Failure = performed.error();
                    return UE_ABI_INTERNAL_ERROR;
                }
                *response = output;
                return UE_ABI_OK;
            }
            catch (const std::bad_alloc&)
            {
                effect.Failure = std::make_error_code(std::errc::not_enough_memory);
                return UE_ABI_RESOURCE_EXHAUSTED;
            }
            catch (...)
            {
                effect.Failure = make_error_code(EErrorCode::InvalidState);
                return UE_ABI_INTERNAL_ERROR;
            }
        }

        [[nodiscard]] static TResult<void> Call(const CallState& state,
                                                contract::ArgumentSequenceView inputs,
                                                invocation::InvocationOutputWriter& writer,
                                                EffectContext* effect)
        {
            if (inputs.size() != 1 || inputs.front().Name != "input")
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto* input = inputs.front().Value.NativeView().TryGet<std::uint64_t>();
            if (!input)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const ue_contribution_effect_bridge bridge{effect, &PerformEffect};
            std::uint64_t output = 0;
            std::uint32_t written = 0;
            state.Called = true;
            state.Status = state.Contribution.Invoke(
                state.Contribution.Retained->Instance, state.Contribution.Ordinal, *input,
                UE_CONTRIBUTION_SCALAR_SIZE, &output, &written, effect ? &bridge : nullptr);
            if (effect && effect->Failure)
                return std::unexpected(effect->Failure);
            if (state.Status != UE_ABI_OK)
                return std::unexpected(StatusError(state.Status));
            if (written != UE_CONTRIBUTION_SCALAR_SIZE)
                return std::unexpected(std::make_error_code(std::errc::protocol_error));
            auto value = information::SemanticValue::Bind(
                state.Output, information::Value::Make<std::uint64_t>(output));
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
            EffectContext effect{access, *call->Effect, {}};
            return Call(*call, inputs, writer, &effect);
        }

        template <typename Execute>
        [[nodiscard]] NativeInvocationResult
        InvokeChecked(const contributions::ContributionBinding& binding, std::uint32_t profile,
                      const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy policy,
                      const Execute& execute)
        {
            using invocation::EInvocationPhase;
            const auto fail = [](std::error_code error)
            {
                return std::unexpected(
                    SNativeInvocationFailure{{EInvocationPhase::Admission, error}});
            };
            const ActivationCoordinator::BusyScope guard{Coordinator_.Busy_};
            if (!guard.Acquired)
                return fail(std::make_error_code(std::errc::device_or_resource_busy));
            if (const auto checked = binding.CheckAssociations(); !checked)
                return fail(checked.error());

            const Entry* selected = nullptr;
            for (const auto& entry : Entries_)
                if (&entry->Descriptor == &binding.Contribution().Descriptor())
                    selected = entry.get();
            if (!selected)
                return fail(make_error_code(EErrorCode::NotFound));
            auto* module = Active(selected->Index);
            if (!module || module->Retained_ != selected->Retained)
                return fail(make_error_code(EErrorCode::InvalidState));

            const auto offered = binding.Contribution().Contract();
            if (!offered || &offered->Signature() != &selected->Contract.Signature() ||
                offered->Conditions() != selected->Contract.Conditions() ||
                offered->Declarations() != selected->Contract.Declarations() ||
                selected->Profile != profile || !Supports(binding.RequestedContract(), profile))
                return fail(std::make_error_code(std::errc::operation_not_supported));

            if (const auto admitted = Admit(*module, evidence, trust, policy); !admitted)
                return fail(admitted.error());
            CallState state{
                *selected,
                *binding.RequestedContract().Signature().Outputs().front().Representation()};
            try
            {
                auto result = execute(state);
                if (!result)
                    return std::unexpected(
                        SNativeInvocationFailure{result.error(), state.Called, state.Status});
                return std::move(*result);
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(SNativeInvocationFailure{
                    {state.Called ? EInvocationPhase::Execution : EInvocationPhase::Admission,
                     std::make_error_code(std::errc::not_enough_memory)},
                    state.Called,
                    state.Status,
                    true});
            }
            catch (...)
            {
                return std::unexpected(SNativeInvocationFailure{
                    {state.Called ? EInvocationPhase::Execution : EInvocationPhase::Admission,
                     make_error_code(EErrorCode::InvalidState)},
                    state.Called,
                    state.Status,
                    true});
            }
        }

        ActivationCoordinator& Coordinator_;
        NativePublication* Next_ = nullptr;
        std::vector<std::shared_ptr<Entry>> Entries_;
        std::unique_ptr<contributions::ContributionCatalog> Catalog_ =
            std::make_unique<contributions::ContributionCatalog>();
        std::array<bool, MaxDependencyCandidates> Published_{};
    };
} // namespace ue::extension
