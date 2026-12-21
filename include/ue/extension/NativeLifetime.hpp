#pragma once

#include <ue/abi/Lifetime.h>
#include <ue/extension/NativePublication.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace ue::extension
{
    static_assert(sizeof(ue_lifetime_descriptor) == UE_LIFETIME_DESCRIPTOR_V1_SIZE);
    static_assert(std::is_standard_layout_v<ue_lifetime_descriptor>);

    enum class ERemovalPhase
    {
        Admission,
        Withdrawal,
        Negotiation,
        Deactivation,
        InstanceRelease,
        ModuleRelease
    };

    enum class ERemovalReason
    {
        Busy,
        InvalidState,
        DependentPresent,
        OutstandingLeases,
        ResourceExhausted,
        InvalidCatalog,
        TrustOrAuthorityRefused,
        InterfaceUnavailable,
        InvalidInterface,
        DeactivationFailed,
        InstanceReleaseFailed,
        ModuleReleaseFailed
    };

    struct SRemovalFailure
    {
        ERemovalPhase Phase;
        ERemovalReason Reason;
        bool Attempted = false;
        bool InstanceReleased = false;
        ue_abi_status Status = UE_ABI_OK;
        ENativeErrorDomain Domain = ENativeErrorDomain::None;
        std::uint64_t NativeCode = 0;
    };

    enum class EModuleDisposition
    {
        RetainedLoadOnly,
        RetainedUntrackedBorrow,
        RetainedProducerPolicy,
        RetainedHostPolicy,
        ReferenceReleased
    };

    struct SRemovalReceipt
    {
        bool InstanceReleased = false;
        EModuleDisposition Module = EModuleDisposition::RetainedLoadOnly;
    };

    // Admission also attests the trusted environment for native lifecycle calls.
    // Unload is a separate, optional positive attestation that the exact module
    // has no remaining native threads, callbacks, aliases, imports or external
    // users that would make releasing the host OS reference unsafe. It must
    // remain true through module destructors. Not an automatic safety proof.
    struct SRemovalPolicy
    {
        SActivationPolicy Admission;
        SActivationPolicy Unload;
    };

    // Scoped to the exact coordinator. Quiesce closes admission and withdraws
    // all its publication batches; Finish never waits on outstanding leases.
    // Owner construction/destruction and enumeration must be externally
    // synchronized as in NativePublication. No native work in destructors.
    class NativeLifetime final
    {
    public:
        explicit NativeLifetime(ActivationCoordinator& coordinator) noexcept
            : Coordinator_(coordinator)
        {
        }
        NativeLifetime(const NativeLifetime&) = delete;
        NativeLifetime& operator=(const NativeLifetime&) = delete;
        NativeLifetime(NativeLifetime&&) = delete;
        NativeLifetime& operator=(NativeLifetime&&) = delete;

        [[nodiscard]] std::expected<void, SRemovalFailure> Quiesce(std::size_t index,
                                                                   const SHostEvidence& evidence,
                                                                   STrustPolicy trust,
                                                                   SActivationPolicy admission)
        {
            using enum ERemovalReason;
            using enum ERemovalPhase;
            const ActivationCoordinator::BusyScope guard{Coordinator_.Busy_};
            if (!guard.Acquired)
                return std::unexpected(SRemovalFailure{Admission, Busy});
            auto* slot = Slot(index);
            if (!slot || (Coordinator_.State(index) != EActivationState::Active &&
                          Coordinator_.State(index) != EActivationState::Loaded))
                return std::unexpected(SRemovalFailure{Admission, InvalidState});
            if (HasDependent(index))
                return std::unexpected(SRemovalFailure{Admission, DependentPresent});
            if (const auto admitted = Admit(*slot, evidence, trust, admission); !admitted)
                return std::unexpected(admitted.error());

            try
            {
                using Staged = std::pair<NativePublication*,
                                         std::unique_ptr<contributions::ContributionCatalog>>;
                std::vector<Staged> staged;
                for (auto* owner = Coordinator_.Publications_; owner; owner = owner->Next_)
                {
                    if (!owner->Published_[index])
                        continue;
                    auto replacement = owner->Without(index);
                    if (!replacement)
                        return std::unexpected(SRemovalFailure{Withdrawal, InvalidCatalog});
                    staged.emplace_back(owner, std::move(*replacement));
                }
                // No further allocation or producer work. All publication views
                // must be externally synchronized with this mutation.
                Coordinator_.RemovalStarted_ = true;
                ActivationCoordinator::SetState(*slot, EActivationState::Quiescing);
                for (auto& [owner, catalog] : staged)
                {
                    owner->Catalog_.swap(catalog);
                    for (auto& entry : owner->Entries_)
                        if (entry->Index == index)
                            entry->Invoke = nullptr;
                }
                return {};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(SRemovalFailure{Withdrawal, ResourceExhausted});
            }
            catch (...)
            {
                return std::unexpected(SRemovalFailure{Withdrawal, InvalidCatalog});
            }
        }

        [[nodiscard]] std::expected<SRemovalReceipt, SRemovalFailure>
        Finish(std::size_t index, const SHostEvidence& evidence, STrustPolicy trust,
               SRemovalPolicy policy)
        {
            using enum ERemovalReason;
            using enum ERemovalPhase;
            const ActivationCoordinator::BusyScope guard{Coordinator_.Busy_};
            if (!guard.Acquired)
                return std::unexpected(SRemovalFailure{Admission, Busy});
            auto* slot = Slot(index);
            if (!slot || Coordinator_.State(index) != EActivationState::Quiescing)
                return std::unexpected(SRemovalFailure{Admission, InvalidState});
            if (HasDependent(index))
                return std::unexpected(SRemovalFailure{Admission, DependentPresent});
            if (slot->LeaseAnchor && slot->LeaseAnchor.use_count() != 1)
                return std::unexpected(SRemovalFailure{Admission, OutstandingLeases});
            if (const auto admitted = Admit(*slot, evidence, trust, policy.Admission); !admitted)
                return std::unexpected(admitted.error());

            auto& module = *slot->Module;
            auto* retained = module.Retained_;
            if (!retained || !retained->Module || retained->Module != module.Module_)
                return std::unexpected(SRemovalFailure{Admission, InvalidState});
            // Load-only modules have no negotiated active lifecycle. Never
            // infer a native release guarantee from absence of an instance.
            if (!retained->Instance)
                return Retire(*slot, {false, EModuleDisposition::RetainedLoadOnly});

            // From symbol lookup onward any failure is terminal. Do not retry
            // a native attempt, even if a resolver/query is the only call.
            ActivationCoordinator::SetState(*slot, EActivationState::Deactivating);
            const auto query = detail::ActivationSymbol<ue_lifetime_query_fn>(
                module.Module_, "ue_extension_lifetime_query");
            const auto deactivate = detail::ActivationSymbol<ue_lifetime_deactivate_fn>(
                module.Module_, "ue_extension_lifetime_deactivate");
            const auto release = detail::ActivationSymbol<ue_lifetime_release_fn>(
                module.Module_, "ue_extension_lifetime_release");
            if (!query || !deactivate || !release)
                return Fail(*slot, {Negotiation, InterfaceUnavailable, true});

            ue_lifetime_descriptor descriptor{};
            auto status = query(retained->Instance, UE_LIFETIME_ABI_MAJOR, UE_LIFETIME_ABI_MINOR,
                                UE_LIFETIME_DESCRIPTOR_V1_SIZE, &descriptor);
            if (status != UE_ABI_OK || descriptor.struct_size != UE_LIFETIME_DESCRIPTOR_V1_SIZE ||
                descriptor.abi_major != UE_LIFETIME_ABI_MAJOR ||
                descriptor.abi_minor != UE_LIFETIME_ABI_MINOR ||
                (descriptor.flags & ~UE_LIFETIME_MODULE_RELEASE_ELIGIBLE) != 0)
                return Fail(*slot, {Negotiation, InvalidInterface, true, false, status});

            status = deactivate(retained->Instance);
            if (status != UE_ABI_OK)
                return Fail(*slot, {Deactivation, DeactivationFailed, true, false, status});

            status = release(retained->Instance);
            if (status != UE_ABI_OK)
                return Fail(*slot, {InstanceRelease, InstanceReleaseFailed, true, false, status});
            retained->Instance = nullptr;

            if (slot->UntrackedBorrow.load(std::memory_order_relaxed))
                return Retire(*slot, {true, EModuleDisposition::RetainedUntrackedBorrow});
            if ((descriptor.flags & UE_LIFETIME_MODULE_RELEASE_ELIGIBLE) == 0)
                return Retire(*slot, {true, EModuleDisposition::RetainedProducerPolicy});
            if (!policy.Unload.Authorize ||
                !policy.Unload.Authorize(module.Metadata(), policy.Unload.Context))
                return Retire(*slot, {true, EModuleDisposition::RetainedHostPolicy});

            // This releases only our loader reference. It is not proof of
            // physical unmapping. Keep the protected file and attempt slot for
            // process lifetime (including Linux /proc/self/fd path identity).
#if defined(_WIN32)
            if (!::FreeLibrary(module.Module_))
                return Fail(*slot, {ModuleRelease, ModuleReleaseFailed, true, true, UE_ABI_OK,
                                    ENativeErrorDomain::Win32,
                                    static_cast<std::uint64_t>(::GetLastError())});
#elif defined(__linux__)
            if (::dlclose(module.Module_) != 0)
                return Fail(*slot, {ModuleRelease, ModuleReleaseFailed, true, true, UE_ABI_OK,
                                    ENativeErrorDomain::DynamicLoader});
#else
            return Retire(*slot, {true, EModuleDisposition::RetainedHostPolicy});
#endif
            retained->Module = nullptr;
            module.Module_ = nullptr;
            return Retire(*slot, {true, EModuleDisposition::ReferenceReleased});
        }

    private:
        [[nodiscard]] ActivationCoordinator::SSlot* Slot(std::size_t index) noexcept
        {
            if (index >= Coordinator_.Slots_.size() || !Coordinator_.Slots_[index].Module)
                return nullptr;
            return &Coordinator_.Slots_[index];
        }

        [[nodiscard]] bool HasDependent(std::size_t index) const noexcept
        {
            for (const auto& relation : Coordinator_.Loader_.Plan_.Relations())
            {
                if (relation.Target != index)
                    continue;
                const auto state = Coordinator_.State(relation.Source);
                if (state && *state != EActivationState::Retired)
                    return true;
            }
            return false;
        }

        [[nodiscard]] static std::expected<void, SRemovalFailure>
        Admit(const ActivationCoordinator::SSlot& slot, const SHostEvidence& evidence,
              STrustPolicy trust, SActivationPolicy admission) noexcept
        {
            const auto checked = NativePublication::Admit(*slot.Module, evidence, trust, admission);
            if (!checked)
                return std::unexpected(SRemovalFailure{
                    ERemovalPhase::Admission,
                    checked.error() == std::make_error_code(std::errc::not_enough_memory)
                        ? ERemovalReason::ResourceExhausted
                        : ERemovalReason::TrustOrAuthorityRefused});
            return {};
        }

        [[nodiscard]] static SRemovalReceipt Retire(ActivationCoordinator::SSlot& slot,
                                                    SRemovalReceipt receipt) noexcept
        {
            ActivationCoordinator::SetState(slot, EActivationState::Retired);
            return receipt;
        }

        [[nodiscard]] static std::unexpected<SRemovalFailure>
        Fail(ActivationCoordinator::SSlot& slot, SRemovalFailure failure) noexcept
        {
            ActivationCoordinator::SetState(slot, EActivationState::RemovalFailed);
            return std::unexpected(failure);
        }

        ActivationCoordinator& Coordinator_;
    };
} // namespace ue::extension
