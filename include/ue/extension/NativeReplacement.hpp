#pragma once

#include <ue/contributions/ContributionResolution.hpp>
#include <ue/extension/NativeLifetime.hpp>

#include <array>
#include <atomic>
#include <expected>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <system_error>
#include <utility>

namespace ue::extension
{
    enum class EReplacementGeneration
    {
        None,
        Original,
        Candidate
    };

    enum class EReplacementPhase
    {
        Admission,
        Planning,
        Preparation,
        Loading,
        Activation,
        Publication,
        Compatibility,
        Withdrawal
    };

    struct SReplacementFailure
    {
        EReplacementPhase Phase;
        std::error_code Error;
        std::optional<SDependencyFailure> Dependency{};
        std::optional<SNativeLoadFailure> Load{};
        std::optional<SActivationFailure> Activation{};
        std::optional<SPublicationFailure> Publication{};
        std::optional<SRemovalFailure> Removal{};
    };

    struct SReplacementPreparationPolicy
    {
        STrustPolicy Trust;
        SNativeEnvironmentPolicy Environment;
        SActivationPolicy Activation;
        SActivationPolicy Publication;
    };

    struct SReplacementAdmission
    {
        STrustPolicy Trust;
        SActivationPolicy Authorize;
    };

    struct SReplacementLease
    {
        EReplacementGeneration Generation;
        ContributionLease Lease;
    };

    // Owns two private, independent, single-extension contexts. One explicit
    // substitution, no automatic retry/revival, no state migration. All calls
    // are serialized by a nonblocking gate, including callbacks. The facade
    // and canonical host definitions must outlive applicable borrowers/calls.
    // Destruction does not invoke native code.
    class NativeReplacement final
    {
    public:
        NativeReplacement() = default;
        NativeReplacement(const NativeReplacement&) = delete;
        NativeReplacement& operator=(const NativeReplacement&) = delete;
        NativeReplacement(NativeReplacement&&) = delete;
        NativeReplacement& operator=(NativeReplacement&&) = delete;

        [[nodiscard]] EReplacementGeneration Current() const noexcept
        {
            return Current_.load(std::memory_order_acquire);
        }

        // Initial publication is visible only after a fully prepared original.
        // Candidate publication stays private until a successful Switch.
        // The metadata and separately observed evidence are caller supplied;
        // the loader independently verifies the protected artifact digest.
        [[nodiscard]] std::expected<void, SReplacementFailure>
        Prepare(EReplacementGeneration generation, const ExtensionMetadata& metadata,
                const std::filesystem::path& path, const SHostEvidence& evidence,
                std::span<const contract::ContractView> contracts,
                SReplacementPreparationPolicy policy)
        {
            using enum EReplacementPhase;
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return Failure(Admission, BusyError());
            if (!metadata.HasValue() || !metadata.Dependencies().empty())
                return Failure(Admission, std::make_error_code(std::errc::operation_not_supported));
            auto* destination = Storage(generation);
            if (!destination || *destination ||
                (generation == EReplacementGeneration::Original &&
                 Current() != EReplacementGeneration::None) ||
                (generation == EReplacementGeneration::Candidate &&
                 Current() != EReplacementGeneration::Original))
                return Failure(Admission, make_error_code(EErrorCode::InvalidState));

            if (generation == EReplacementGeneration::Candidate &&
                (metadata.Id() != Original_->Metadata.Id() ||
                 information::VersionsEqual(metadata.Version(), Original_->Metadata.Version()) ||
                 metadata.DeclaredSha256() == Original_->Metadata.DeclaredSha256()))
                return Failure(Admission, std::make_error_code(std::errc::invalid_argument));

            auto clone = metadata.Clone();
            auto owned = metadata.Clone();
            if (!clone || !owned)
                return Failure(Planning, std::make_error_code(std::errc::not_enough_memory));
            const std::array assessments{
                TrustAssessment::Evaluate(std::move(*clone), evidence, policy.Trust)};
            if (!assessments.front().IsApproved() || !policy.Activation.Authorize ||
                !policy.Activation.Authorize(metadata, policy.Activation.Context) ||
                !policy.Publication.Authorize ||
                !policy.Publication.Authorize(metadata, policy.Publication.Context))
                return Failure(Admission, std::make_error_code(std::errc::permission_denied));
            auto plan = DependencyPlan::Resolve(assessments);
            if (!plan)
            {
                SReplacementFailure failure{Planning, std::make_error_code(std::errc::invalid_argument)};
                failure.Dependency = plan.error();
                return std::unexpected(failure);
            }
            if (plan->Order().size() != 1 || !plan->Relations().empty())
                return Failure(Planning, std::make_error_code(std::errc::operation_not_supported));

            try
            {
                // Commit ownership before any native attempt. Failures after
                // this point preserve the exact context for explicit cleanup.
                *destination = std::make_unique<Generation>(std::move(*owned), std::move(*plan));
            }
            catch (const std::bad_alloc&)
            {
                return Failure(Preparation, std::make_error_code(std::errc::not_enough_memory));
            }
            auto& target = **destination;
            auto prepared = target.Coordinator.PrepareNext(path, policy.Environment);
            if (!prepared)
                return LoadFailure(Preparation, prepared.error());
            // Trust was checked against the supplied observed digest above.
            auto loaded = target.Coordinator.LoadNext(std::move(*prepared),
                                                       *evidence.ObservedMetadata,
                                                       policy.Trust, policy.Environment);
            if (!loaded)
                return LoadFailure(Loading, loaded.error());
            target.Index = *loaded;
            const auto activated = target.Coordinator.Activate(*loaded, evidence, policy.Trust,
                                                               policy.Activation);
            if (!activated)
            {
                SReplacementFailure failure{Activation, make_error_code(EErrorCode::InvalidState)};
                failure.Activation = activated.error();
                return std::unexpected(failure);
            }
            const auto published = target.Publication.Publish(*loaded, contracts, evidence,
                                                               policy.Trust, policy.Publication);
            if (!published)
            {
                SReplacementFailure failure{Publication, published.error().Error};
                failure.Publication = published.error();
                return std::unexpected(failure);
            }
            target.Ready = true;
            if (generation == EReplacementGeneration::Original)
                Current_.store(generation, std::memory_order_release);
            return {};
        }

        // Exact preservation of the initial public key set, kinds, profiles
        // and directly compatible canonical contracts. No implicit grant
        // transfer; every invocation supplies its own admission and scope.
        [[nodiscard]] std::expected<void, SReplacementFailure>
        Switch(const SHostEvidence& originalEvidence, SReplacementAdmission originalAdmission,
               const SHostEvidence& candidateEvidence, SReplacementAdmission candidateAdmission)
        {
            using enum EReplacementPhase;
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return Failure(Admission, BusyError());
            if (Current() != EReplacementGeneration::Original || !Original_ || !Candidate_ ||
                !Original_->Ready || !Candidate_->Ready ||
                Original_->Coordinator.State(*Original_->Index) != EActivationState::Active ||
                Candidate_->Coordinator.State(*Candidate_->Index) != EActivationState::Active)
                return Failure(Admission, make_error_code(EErrorCode::InvalidState));

            const auto& candidate = Candidate_->Metadata;
            auto clone = candidate.Clone();
            if (!clone)
                return Failure(Admission, std::make_error_code(std::errc::not_enough_memory));
            if (!TrustAssessment::Evaluate(std::move(*clone), candidateEvidence,
                                           candidateAdmission.Trust).IsApproved() ||
                !candidateAdmission.Authorize.Authorize ||
                !candidateAdmission.Authorize.Authorize(candidate,
                                                          candidateAdmission.Authorize.Context))
                return Failure(Admission, std::make_error_code(std::errc::permission_denied));

            const auto oldEntries = Original_->Publication.Catalog_->Entries();
            const auto newEntries = Candidate_->Publication.Catalog_->Entries();
            if (oldEntries.size() != newEntries.size() || oldEntries.empty())
                return Failure(Compatibility, std::make_error_code(std::errc::operation_not_supported));
            for (const auto& entry : oldEntries)
            {
                const auto oldContract = entry.Contribution.Contract();
                if (!oldContract)
                    return Failure(Compatibility, make_error_code(EErrorCode::InvalidState));
                const auto& descriptor = entry.Contribution.Descriptor();
                const auto match = contributions::ResolveExplicit(
                    newEntries, descriptor.Id(), descriptor.Version(), {*oldContract});
                if (!match)
                    return Failure(Compatibility, match.error());
                if (descriptor.Kind() != match->Contribution.Descriptor().Kind())
                    return Failure(Compatibility,
                                   std::make_error_code(std::errc::operation_not_supported));
            }

            // NativeLifetime stages all fallible catalog changes before
            // closing admission. Once successful, this atomic store is the
            // only remaining step. No callbacks or allocations intervene.
            const auto withdrawn = Original_->Lifetime.Quiesce(
                *Original_->Index, originalEvidence, originalAdmission.Trust,
                originalAdmission.Authorize);
            if (!withdrawn)
            {
                SReplacementFailure failure{Withdrawal, make_error_code(EErrorCode::InvalidState)};
                failure.Removal = withdrawn.error();
                return std::unexpected(failure);
            }
            Current_.store(EReplacementGeneration::Candidate, std::memory_order_release);
            return {};
        }

        [[nodiscard]] TResult<SReplacementLease>
        Acquire(const information::ContributionId& id, SVersion version,
                const contributions::SResolutionRequirements& requirements)
        {
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return std::unexpected(BusyError());
            auto* target = Operational();
            if (!target)
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            // A custom assessor could retain an untracked private descriptor.
            // This initial facade only admits the built-in resolution path.
            if (requirements.AssessProperty)
                return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
            try
            {
                const auto resolved = contributions::ResolveExplicit(
                    target->Publication.Catalog_->Entries(), id, version, requirements);
                if (!resolved)
                    return std::unexpected(resolved.error());
                auto lease = target->Publication.Acquire(id, version);
                if (!lease)
                    return std::unexpected(lease.error());
                return SReplacementLease{Current(), std::move(*lease)};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
        }

        [[nodiscard]] NativeInvocationResult
        Invoke(const contributions::ContributionBinding& binding,
               contract::ArgumentSequenceView inputs, const SHostEvidence& evidence,
               STrustPolicy trust, SActivationPolicy admission,
               invocation::SInvocationPolicy policy = {})
        {
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return InvocationFailure(BusyError());
            auto* target = Operational();
            if (!target)
                return InvocationFailure(make_error_code(EErrorCode::InvalidState));
            return target->Publication.Invoke(binding, inputs, evidence, trust, admission, policy);
        }

        [[nodiscard]] NativeInvocationResult
        InvokeProtected(const contributions::ContributionBinding& binding,
                        contract::ArgumentSequenceView inputs, const SHostEvidence& evidence,
                        STrustPolicy trust, SActivationPolicy admission,
                        authority::EffectBindings effects, authority::AuthorityScopeView scope,
                        invocation::SProtectedInvocationPolicy policy = {})
        {
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return InvocationFailure(BusyError());
            auto* target = Operational();
            if (!target)
                return InvocationFailure(make_error_code(EErrorCode::InvalidState));
            return target->Publication.InvokeProtected(binding, inputs, evidence, trust, admission,
                                                       effects, scope, policy);
        }

        // Explicitly stop the operational service. This does not select or
        // revive another generation. FinishInactive can then release it.
        [[nodiscard]] std::expected<void, SRemovalFailure>
        WithdrawCurrent(const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy policy)
        {
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return std::unexpected(SRemovalFailure{ERemovalPhase::Admission, ERemovalReason::Busy});
            auto* target = Operational();
            if (!target || !target->Index)
                return std::unexpected(SRemovalFailure{ERemovalPhase::Admission,
                                                       ERemovalReason::InvalidState});
            const auto withdrawn = target->Lifetime.Quiesce(*target->Index, evidence, trust, policy);
            if (!withdrawn)
                return std::unexpected(withdrawn.error());
            Current_.store(EReplacementGeneration::None, std::memory_order_release);
            return {};
        }

        // Explicit cleanup of an inactive prepared/failed generation.
        // May defer for leases or retain uncertain native state. Never
        // withdraw the current generation or retry a native lifecycle attempt.
        [[nodiscard]] std::expected<SRemovalReceipt, SRemovalFailure>
        FinishInactive(EReplacementGeneration generation, const SHostEvidence& evidence,
                       STrustPolicy trust, SRemovalPolicy policy)
        {
            const Gate gate{Busy_};
            if (!gate.Acquired)
                return std::unexpected(SRemovalFailure{ERemovalPhase::Admission, ERemovalReason::Busy});
            auto* storage = Storage(generation);
            if (!storage || !*storage || generation == Current() || !(*storage)->Index)
                return std::unexpected(SRemovalFailure{ERemovalPhase::Admission,
                                                       ERemovalReason::InvalidState});
            auto& target = **storage;
            const auto state = target.Coordinator.State(*target.Index);
            if (state == EActivationState::Active || state == EActivationState::Loaded)
            {
                const auto withdrawn = target.Lifetime.Quiesce(*target.Index, evidence, trust,
                                                               policy.Admission);
                if (!withdrawn)
                    return std::unexpected(withdrawn.error());
            }
            return target.Lifetime.Finish(*target.Index, evidence, trust, policy);
        }

    private:
        struct Generation
        {
            Generation(ExtensionMetadata metadata, DependencyPlan plan)
                : Metadata(std::move(metadata)), Coordinator(std::move(plan)),
                  Publication(Coordinator), Lifetime(Coordinator)
            {
            }
            ExtensionMetadata Metadata;
            ActivationCoordinator Coordinator;
            NativePublication Publication;
            NativeLifetime Lifetime;
            std::optional<std::size_t> Index;
            bool Ready = false;
        };

        struct Gate
        {
            explicit Gate(std::atomic_flag& flag) noexcept
                : Flag(flag), Acquired(!flag.test_and_set(std::memory_order_acquire))
            {
            }
            ~Gate()
            {
                if (Acquired)
                    Flag.clear(std::memory_order_release);
            }
            Gate(const Gate&) = delete;
            Gate& operator=(const Gate&) = delete;
            std::atomic_flag& Flag;
            const bool Acquired;
        };

        [[nodiscard]] std::unique_ptr<Generation>* Storage(EReplacementGeneration generation) noexcept
        {
            switch (generation)
            {
            case EReplacementGeneration::Original:
                return &Original_;
            case EReplacementGeneration::Candidate:
                return &Candidate_;
            default:
                return nullptr;
            }
        }

        [[nodiscard]] Generation* Operational() noexcept
        {
            auto* storage = Storage(Current());
            return storage ? storage->get() : nullptr;
        }

        [[nodiscard]] static std::error_code BusyError() noexcept
        {
            return std::make_error_code(std::errc::device_or_resource_busy);
        }

        [[nodiscard]] static std::unexpected<SReplacementFailure>
        Failure(EReplacementPhase phase, std::error_code error) noexcept
        {
            return std::unexpected(SReplacementFailure{phase, error});
        }

        [[nodiscard]] static std::unexpected<SReplacementFailure>
        LoadFailure(EReplacementPhase phase, const SNativeLoadFailure& error) noexcept
        {
            SReplacementFailure failure{phase, make_error_code(EErrorCode::InvalidState)};
            failure.Load = error;
            return std::unexpected(failure);
        }

        [[nodiscard]] static NativeInvocationResult InvocationFailure(std::error_code error) noexcept
        {
            return std::unexpected(SNativeInvocationFailure{
                {invocation::EInvocationPhase::Admission, error}});
        }

        std::unique_ptr<Generation> Original_;
        std::unique_ptr<Generation> Candidate_;
        std::atomic<EReplacementGeneration> Current_{EReplacementGeneration::None};
        std::atomic_flag Busy_{};
    };
} // namespace ue::extension
