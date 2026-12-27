#include "Discovery.hpp"

#include <algorithm>
#include <new>
#include <utility>

namespace ue::host
{
    namespace
    {
        bool SameContract(contract::ContractView a, contract::ContractView b) noexcept
        {
            return &a.Signature() == &b.Signature() && a.Conditions() == b.Conditions() &&
                   a.Declarations() == b.Declarations();
        }

        bool ValidOffers(const SProfile& profile)
        {
            std::vector<const SOffer*> keys;
            for (const auto& module : profile.Modules)
            {
                for (const auto& offer : module.Offers)
                {
                    if (std::ranges::count_if(profile.Contracts, [&](auto contract)
                                              { return SameContract(offer.Contract, contract); }) !=
                        1)
                        return false;
                    if (std::ranges::any_of(keys,
                                            [&](const auto* key)
                                            {
                                                return key->Id == offer.Id &&
                                                       information::VersionsEqual(key->Version,
                                                                                  offer.Version);
                                            }))
                        return false;
                    keys.push_back(&offer);
                }
            }
            return true;
        }
    } // namespace

    bool FitsInventory(std::span<const SProfile> profiles, std::size_t limit) noexcept
    {
        if (limit > MaximumContributions || profiles.size() > extension::MaxDependencyCandidates)
            return false;
        for (const auto& profile : profiles)
        {
            if (!profile.Id.HasValue() ||
                profile.Id.Text().size() > extension::MaxExtensionIdBytes ||
                profile.Modules.empty() ||
                profile.Modules.size() > extension::MaxDependencyCandidates ||
                profile.Contracts.empty() || profile.Contracts.size() > MaximumContributions)
                return false;
            for (const auto& module : profile.Modules)
            {
                if (!module.Declaration.HasValue() || module.Offers.empty() ||
                    module.Offers.size() > UE_CONTRIBUTION_MAX_COUNT ||
                    module.Offers.size() > limit)
                    return false;
                for (const auto& offer : module.Offers)
                {
                    if (!offer.Id.HasValue() || !offer.Kind.HasValue() ||
                        offer.Id.Text().size() >= UE_CONTRIBUTION_ID_CAPACITY ||
                        offer.Kind.Text().size() >= UE_CONTRIBUTION_ID_CAPACITY ||
                        !offer.Contract.CheckAssociations() ||
                        offer.Contract.Signature().Descriptor().Id().Text().size() >=
                            UE_CONTRIBUTION_ID_CAPACITY)
                        return false;
                }
                limit -= module.Offers.size();
            }
        }
        return true;
    }

    ECode DiscoveryCode(EDiscoveryError failure) noexcept
    {
        using enum EDiscoveryError;
        switch (failure)
        {
        case None:
            return ECode::Ok;
        case Deadline:
            return ECode::DeadlineExceeded;
        case Resources:
        case Capacity:
            return ECode::LimitExceeded;
        case Trust:
            return ECode::Denied;
        case Inventory:
        case Incompatible:
        case Dependencies:
        case Verification:
            return ECode::Incompatible;
        case Observation:
            return ECode::InternalError;
        default:
            return ECode::ActivationFailed;
        }
    }

    SDiscoveryReport Discovery::Run(Environment& environment, const SProfile& profile,
                                    Visitor visitor, void* context,
                                    const SDeadline* deadline) noexcept
    {
        SDiscoveryReport report;
        if (environment.State_ != EEnvironmentState::Running || !environment.Catalog_)
        {
            report.Failure = EDiscoveryError::Busy;
            return report;
        }
        const auto count = environment.Catalog_->Entries().size();
        const auto limit = environment.Config_.MaxContributions();
        if (!visitor || count > limit || !FitsInventory({&profile, 1}, limit - count))
        {
            report.Failure = EDiscoveryError::Capacity;
            return report;
        }

        environment.State_ = EEnvironmentState::Discovering;
        Discovery session{profile, report, deadline};
        try
        {
            report.Failure = session.Stage(*environment.Catalog_);
            if (report.Failure == EDiscoveryError::None && !visitor(session, context))
                report.Failure = EDiscoveryError::Observation;
        }
        catch (const std::bad_alloc&)
        {
            report.Failure = EDiscoveryError::Resources;
        }
        catch (...)
        {
            report.Failure = EDiscoveryError::Observation;
        }
        if (report.Failure != EDiscoveryError::None)
            report.DeadlineExpired = session.Expired();
        session.Close();
        environment.State_ = EEnvironmentState::Running;
        return report;
    }

    EDiscoveryError Discovery::Stage(const contributions::ContributionCatalog& base)
    {
        using namespace extension;
        using enum EDiscoveryError;
        if (!ValidOffers(Profile_) || !Profile_.Admission.Authorize ||
            !Profile_.EnvironmentPolicy.Evaluate)
            return Inventory;

        std::vector<TrustAssessment> assessments;
        assessments.reserve(Profile_.Modules.size());
        for (const auto& module : Profile_.Modules)
        {
            if (Expired())
                return Deadline;
            const auto& declared = module.Declaration;
            if (!declared.HasValue() || !module.Path.is_absolute())
                return Inventory;
            if (!std::ranges::any_of(declared.AbiVersions(), abi::IsKnownAbiVersion))
                return Incompatible;
            auto clone = declared.Clone();
            if (!clone)
                return Resources;
            assessments.push_back(
                TrustAssessment::Evaluate(std::move(*clone), module.Evidence, Profile_.Trust));
            if (!assessments.back().IsApproved() ||
                !Profile_.Admission.Authorize(declared, Profile_.Admission.Context) ||
                !Profile_.EnvironmentPolicy.Evaluate(ENativeEnvironmentStage::Prepare, declared,
                                                     module.Path,
                                                     Profile_.EnvironmentPolicy.Context))
                return Trust;
        }
        auto plan = DependencyPlan::Resolve(assessments);
        if (!plan)
            return Dependencies;
        Report_.OptionalOmissions = plan->Omitted().size();
        for (const auto index : plan->Order())
        {
            const auto found = std::ranges::find_if(
                Profile_.Modules, [&](const auto& module)
                { return module.Declaration.Matches(plan->Candidates()[index]); });
            if (found == Profile_.Modules.end())
                return Inventory;
            Order_.push_back({&*found, index});
        }
        if (Order_.size() != Profile_.Modules.size())
            return Dependencies;
        Catalog_ = std::make_unique<contributions::ContributionCatalog>();
        for (const auto& entry : base.Entries())
            if (!Catalog_->Register(entry.Contribution, entry.Availability))
                return Inventory;
        // The coordinator contains all 128 slots. Allocate once after admission
        // to keep the request stack small and its address stable.
        Coordinator_ = std::make_unique<ActivationCoordinator>(std::move(*plan));
        Publication_.emplace(*Coordinator_);
        for (auto& slot : Order_)
        {
            const auto& module = *slot.Module;
            if (Expired())
                return Deadline;
            auto prepared = Coordinator_->PrepareNext(module.Path, Profile_.EnvironmentPolicy);
            if (!prepared)
                return Preparation;
            if (Expired())
                return Deadline;
            const auto loaded =
                Coordinator_->LoadNext(std::move(*prepared), *module.Evidence.ObservedMetadata,
                                       Profile_.Trust, Profile_.EnvironmentPolicy);
            if (!loaded)
            {
                Report_.NativeCodeMayHaveRun |= loaded.error().NativeCodeMayHaveRun();
                return Load;
            }
            Report_.NativeCodeMayHaveRun = true;
            if (*loaded != slot.Index)
                return Load;
            if (Expired())
                return Deadline;
            const auto activated = Coordinator_->Activate(slot.Index, module.Evidence,
                                                          Profile_.Trust, Profile_.Admission);
            if (!activated)
            {
                Report_.UnconfirmedActivationCleanup =
                    activated.error().Cleanup == EActivationCleanup::Unconfirmed;
                return Activation;
            }
            if (Expired())
                return Deadline;
            if (auto result = Publish(slot); result != None)
                return result;
        }
        return None;
    }

    EDiscoveryError Discovery::Publish(SSlot& slot)
    {
        using enum EDiscoveryError;
        const auto& module = *slot.Module;
        const auto before = Publication_->Count();
        if (!Publication_->Publish(slot.Index, Profile_.Contracts, module.Evidence, Profile_.Trust,
                                   Profile_.Admission))
            return Publication;
        if (Publication_->Count() != before + module.Offers.size())
            return Verification;

        slot.FirstLease = Leases_.size();
        for (const auto& offer : module.Offers)
        {
            auto lease = Publication_->Acquire(offer.Id, offer.Version);
            if (!lease)
                return Verification;
            auto view = lease->View();
            if (!view || view->Descriptor().Origin() != module.Declaration.Id() ||
                view->Descriptor().Kind() != offer.Kind || !view->Contract() ||
                !SameContract(*view->Contract(), offer.Contract))
                return Verification;
            Leases_.emplace_back(std::move(*lease));
            ++slot.Count;
            if (!Catalog_->Register(*view, contributions::EContributionAvailability::Available))
                return Verification;
        }
        return None;
    }

    std::vector<SListing> Discovery::Snapshot() const
    {
        std::vector<SListing> result;
        if (Busy_)
            return result;
        for (const auto& entry : Catalog_->Entries())
        {
            const auto& descriptor = entry.Contribution.Descriptor();
            const auto contract = entry.Contribution.Contract();
            if (!contract)
                continue;
            const auto& signature = contract->Signature().Descriptor();
            result.push_back(
                {std::string(descriptor.Id().Text()), descriptor.Version(),
                 std::string(descriptor.Kind().Text()),
                 descriptor.Origin() ? std::string(descriptor.Origin()->Text()) : std::string{},
                 std::string(signature.Id().Text()), signature.Version()});
        }
        return result;
    }

    TResult<extension::ContributionLease> Discovery::Acquire(const information::ContributionId& id,
                                                             std::optional<SVersion> version)
    {
        if (Busy_)
            return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
        std::optional<SVersion> selected;
        for (const auto& entry : Catalog_->Entries())
        {
            const auto& descriptor = entry.Contribution.Descriptor();
            if (descriptor.Id() != id ||
                (version && !information::VersionsEqual(*version, descriptor.Version())))
                continue;
            if (selected)
                return std::unexpected(make_error_code(EErrorCode::Ambiguous));
            selected = descriptor.Version();
        }
        if (!selected)
            return std::unexpected(make_error_code(EErrorCode::NotFound));
        return Publication_->Acquire(id, *selected);
    }

    std::expected<extension::SRemovalReceipt, extension::ERemovalReason>
    Discovery::Withdraw(const information::ExtensionId& id) noexcept
    {
        using enum extension::ERemovalReason;
        if (Busy_)
            return std::unexpected(Busy);
        for (const auto& slot : Order_)
            if (slot.Module->Declaration.Id() == id)
            {
                Busy_ = true;
                auto result = Retire(slot);
                Busy_ = false;
                return result;
            }
        return std::unexpected(InvalidState);
    }

    std::expected<extension::SRemovalReceipt, extension::ERemovalReason>
    Discovery::Retire(const SSlot& slot) noexcept
    {
        using namespace extension;
        using enum ERemovalReason;
        const auto& module = *slot.Module;
        NativeLifetime lifetime{*Coordinator_};
        const auto state = Coordinator_->State(slot.Index);
        if (state == EActivationState::Loaded || state == EActivationState::Active)
        {
            // Validate and allocate before closing admission. During whole-session
            // shutdown the visible catalog has already been withdrawn.
            std::unique_ptr<contributions::ContributionCatalog> staged;
            if (Catalog_)
            {
                try
                {
                    staged = std::make_unique<contributions::ContributionCatalog>();
                    for (const auto& entry : Catalog_->Entries())
                        if (!OwnedBy(slot, entry.Contribution) &&
                            !staged->Register(entry.Contribution, entry.Availability))
                            return std::unexpected(InvalidCatalog);
                }
                catch (...)
                {
                    return std::unexpected(ResourceExhausted);
                }
            }
            const auto closed =
                lifetime.Quiesce(slot.Index, module.Evidence, Profile_.Trust, Profile_.Admission);
            if (!closed)
                return std::unexpected(closed.error().Reason);
            Catalog_ = std::move(staged);
            for (std::size_t i = 0; i < slot.Count; ++i)
                Leases_[slot.FirstLease + i].reset();
        }
        else if (state != EActivationState::Quiescing)
            return std::unexpected(InvalidState);

        const auto receipt =
            lifetime.Finish(slot.Index, module.Evidence, Profile_.Trust, {Profile_.Admission, {}});
        if (!receipt)
            return std::unexpected(receipt.error().Reason);
        if (receipt->InstanceReleased)
            ++Report_.ReleasedInstances;
        ++Report_.RetainedModules;
        return *receipt;
    }

    bool Discovery::OwnedBy(const SSlot& slot, contributions::ContributionView view) const noexcept
    {
        for (std::size_t i = 0; i < slot.Count; ++i)
        {
            const auto& lease = Leases_[slot.FirstLease + i];
            if (lease && &lease->View()->Descriptor() == &view.Descriptor())
                return true;
        }
        return false;
    }

    void Discovery::Close() noexcept
    {
        Busy_ = true;
        Catalog_.reset();
        if (!Coordinator_)
            return;
        for (auto it = Order_.rbegin(); it != Order_.rend(); ++it)
        {
            const auto state = Coordinator_->State(it->Index);
            if (!state || state == extension::EActivationState::Retired)
                continue;
            if (state == extension::EActivationState::ActivationFailed)
            {
                ++Report_.RetainedModules;
                continue;
            }
            if (state == extension::EActivationState::RemovalFailed)
            {
                ++Report_.RetainedModules;
                if (!Report_.Cleanup)
                    Report_.Cleanup = extension::ERemovalReason::InvalidState;
                continue;
            }
            const auto result = Retire(*it);
            if (!result)
            {
                ++Report_.RetainedModules;
                if (!Report_.Cleanup)
                    Report_.Cleanup = result.error();
            }
        }
    }
} // namespace ue::host
