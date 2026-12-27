#pragma once

#include "Environment.hpp"
#include "Invocation.hpp"

#include <ue/extension/NativeLifetime.hpp>
#include <ue/process/ExternalSession.hpp>

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ue::host
{
    // Private deployment inputs. Operators select a profile, never supply its
    // policies. Keep every referenced definition, observation and policy alive
    // and stable throughout the request, including explicit cleanup.
    struct SOffer
    {
        information::ContributionId Id;
        SVersion Version;
        information::ContributionKindId Kind;
        contract::ContractView Contract;
    };

    struct SModule
    {
        const extension::ExtensionMetadata& Declaration;
        std::filesystem::path Path;
        extension::SHostEvidence Evidence;
        std::span<const SOffer> Offers;
    };

    // Immutable deployment-owned inputs, never derived from operator documents.
    struct SExternalSource
    {
        information::ExtensionId Origin;
        const process::SProcessSpecification& Specification;
        std::span<const SOffer> Offers;
        process::SProcessPolicy Process;
        process::SEndpointTransferPolicy Transfer;
        process::SSessionPolicy Session;
    };

    // A trusted deployment admits one exact offer and separately approves
    // the actual operation and requirement before any grant is issued.
    struct SInvocationPolicy
    {
        bool (*Admit)(const SOffer&, std::uint64_t, void*) noexcept = nullptr;
        std::optional<SApprovedEffect> (*Approve)(const SOffer&,
                                                  const authority::ProtectedOperation&,
                                                  const contract::ContractProperty&,
                                                  void*) noexcept = nullptr;
        TResult<void> (*Perform)(const SOffer&, std::uint64_t, std::uint64_t&, void*) = nullptr;
        void* Context = nullptr;
    };

    struct SCompositionPlan;

    // Trusted application deployment policy, independent of producer admission.
    // The operator document can neither supply nor replace these callbacks.
    struct SCompositionAdmission
    {
        bool (*Plan)(const SCompositionPlan&, std::uint64_t, void*) noexcept = nullptr;
        bool (*Node)(const SCompositionPlan&, std::size_t, std::size_t, const SOffer&,
                     std::uint64_t, void*) noexcept = nullptr;
        void* Context = nullptr;
    };

    struct SProfile
    {
        information::ExtensionId Id;
        std::span<const SModule> Modules;
        std::span<const contract::ContractView> Contracts;
        extension::STrustPolicy Trust;
        extension::SNativeEnvironmentPolicy EnvironmentPolicy;
        extension::SActivationPolicy Admission;
        SInvocationPolicy Invocation = {};
        SCompositionAdmission Composition = {};
        std::span<const SExternalSource> External = {};
    };

    struct SListing
    {
        std::string Id;
        SVersion Version;
        std::string Kind;
        std::string Origin;
        std::string Contract;
        SVersion ContractVersion;
    };

    enum class EDiscoveryError
    {
        None,
        Busy,
        Deadline,
        Inventory,
        Capacity,
        Trust,
        Incompatible,
        Dependencies,
        Preparation,
        Load,
        Activation,
        Publication,
        Verification,
        Observation,
        Resources
    };

    struct SDiscoveryReport
    {
        EDiscoveryError Failure = EDiscoveryError::None;
        std::optional<extension::ERemovalReason> Cleanup;
        bool NativeCodeMayHaveRun = false;
        bool DeadlineExpired = false;
        bool UnconfirmedActivationCleanup = false;
        std::size_t OptionalOmissions = 0;
        std::size_t ReleasedInstances = 0;
        std::size_t RetainedModules = 0;
        bool ExternalCodeMayHaveRun = false;
        bool ExternalCleanupUnconfirmed = false;
        std::size_t ClosedExternalSessions = 0;
    };

    [[nodiscard]] ECode DiscoveryCode(EDiscoveryError failure) noexcept;

    [[nodiscard]] bool FitsInventory(std::span<const SProfile> profiles,
                                     std::size_t limit) noexcept;

    enum class EDiscoveryMode
    {
        NativeOnly,
        IncludeExternal
    };

    // Borrowed only for the current visitor; never retain after discovery closes.
    struct SExternalBinding
    {
        process::ExternalSession& Session;
        contributions::ContributionView View;
    };

    // Common transport observation, also used by the M07 adapter.
    void ObserveExternal(SOutcome& status,
                         const process::ExternalInvocationResult& result) noexcept;

    // Serial, one-shot scope. Only the visitor sees the fully staged catalog.
    // Views derived from acquired leases cannot outlive their canonical owners.
    class Discovery final
    {
    public:
        using Visitor = bool (*)(Discovery&, void*);
        [[nodiscard]] static SDiscoveryReport
        Run(Environment& environment, const SProfile& profile, Visitor visitor, void* context,
            const SDeadline* deadline = nullptr,
            EDiscoveryMode mode = EDiscoveryMode::NativeOnly) noexcept;
        Discovery(const Discovery&) = delete;
        Discovery& operator=(const Discovery&) = delete;
        [[nodiscard]] std::vector<SListing> Snapshot() const;
        [[nodiscard]] TResult<extension::ContributionLease>
        Acquire(const information::ContributionId& id, std::optional<SVersion> version = {});
        [[nodiscard]] TResult<SExternalBinding> AcquireExternal(const SExternalSource& source,
                                                                const SOffer& offer) noexcept;
        [[nodiscard]] std::expected<extension::SRemovalReceipt, extension::ERemovalReason>
        Withdraw(const information::ExtensionId& id) noexcept;

    private:
        friend class Invocation;
        friend class CompositionRun;
        struct SSlot
        {
            const SModule* Module;
            std::size_t Index;
            std::size_t FirstLease = 0;
            std::size_t Count = 0;
        };
        explicit Discovery(const SProfile& profile, SDiscoveryReport& report,
                           const SDeadline* deadline)
            : Profile_(profile), Report_(report), Deadline_(deadline)
        {
        }
        EDiscoveryError Stage(const contributions::ContributionCatalog& base);
        EDiscoveryError StageNative();
        EDiscoveryError StageExternal(const SExternalSource& source,
                                      process::PreparedProcess prepared);
        EDiscoveryError Publish(SSlot& slot);
        bool OwnedBy(const SSlot& slot, contributions::ContributionView view) const noexcept;
        void Close() noexcept;
        std::expected<extension::SRemovalReceipt, extension::ERemovalReason>
        Retire(const SSlot& slot) noexcept;

        const SProfile& Profile_;
        SDiscoveryReport& Report_;
        const SDeadline* Deadline_;
        bool Expired() const noexcept
        {
            return Deadline_ && Deadline_->Expired();
        }
        std::vector<SSlot> Order_;
        std::unique_ptr<extension::ActivationCoordinator> Coordinator_;
        std::optional<extension::NativePublication> Publication_;
        std::vector<std::optional<extension::ContributionLease>> Leases_;
        std::vector<std::unique_ptr<process::ExternalSession>> External_;
        std::unique_ptr<contributions::ContributionCatalog> Catalog_;
        bool Busy_ = false;
    };
} // namespace ue::host
