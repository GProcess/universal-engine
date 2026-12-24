#pragma once

#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/information/Identity.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::extension
{
    // All referenced definitions must remain live and stable while registered.
    // The introducing contribution is distinct from the accepted contract.
    struct SPointDefinition
    {
        const information::ExtensionPointId Id;
        const SVersion Version;
        const contributions::ContributionView Owner;
        const contract::ContractView Contract;

        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (!Id.HasValue())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            if (const auto checked = Owner.CheckAssociations(); !checked)
            {
                return checked;
            }
            const auto checked = contract::CompareContracts(Contract, Contract);
            if (!checked)
            {
                return std::unexpected(checked.error());
            }
            return {};
        }
    };

    enum class EPointAction
    {
        RegisterPoint,
        Associate,
        SetAvailability,
        WithdrawAssociation,
        WithdrawPoint,
        Consume
    };

    // Trusted host policy checks applicable current owner/provider state, trust,
    // lifetime and permission. Null policy denies. Claimed origin is not trust.
    using PointAdmissionOperation = TResult<void> (*)(
        EPointAction, const SPointDefinition&, const contributions::SContributionRegistration*);

    struct SPointLimits
    {
        std::size_t MaxPoints;
        std::size_t MaxAssociations;
    };

    class PointCatalog;

    // Identity tokens retain only a small opaque scope anchor, not definitions
    // or an extension lifetime. No token from another scope is accepted.
    class PointHandle final
    {
    public:
        PointHandle(const PointHandle&) noexcept = default;
        PointHandle(PointHandle&&) noexcept = default;
        PointHandle& operator=(const PointHandle&) noexcept = default;
        PointHandle& operator=(PointHandle&&) noexcept = default;

    private:
        friend class PointCatalog;
        struct SScope
        {
        };
        PointHandle(std::shared_ptr<const SScope> scope, std::uint64_t serial) noexcept
            : Scope_(std::move(scope)), Serial_(serial)
        {
        }
        std::shared_ptr<const SScope> Scope_;
        std::uint64_t Serial_;
    };

    class PointBinding final
    {
    public:
        PointBinding(const PointBinding&) noexcept = default;
        PointBinding(PointBinding&&) noexcept = default;
        PointBinding& operator=(const PointBinding&) = delete;
        PointBinding& operator=(PointBinding&&) = delete;

    private:
        friend class PointCatalog;
        PointBinding(PointHandle point, std::uint64_t serial,
                     contributions::ContributionBinding binding) noexcept
            : Point_(std::move(point)), Serial_(serial), Binding_(binding)
        {
        }
        PointHandle Point_;
        std::uint64_t Serial_;
        contributions::ContributionBinding Binding_;
    };

    // Optional scoped adapter. Owns associations, not point/contract/provider
    // definitions or native module leases. External synchronization is required.
    // Keep definitions and any required native leases alive for mediated use,
    // callbacks and borrowed results. A token itself is not a lease or grant.
    class PointCatalog final
    {
    public:
        explicit PointCatalog(SPointLimits limits)
            : Limits_(limits), Scope_(std::make_shared<const PointHandle::SScope>())
        {
        }

        PointCatalog(const PointCatalog&) = delete;
        PointCatalog(PointCatalog&&) = delete;
        PointCatalog& operator=(const PointCatalog&) = delete;
        PointCatalog& operator=(PointCatalog&&) = delete;

        [[nodiscard]] TResult<PointHandle>
        RegisterPoint(std::reference_wrapper<const SPointDefinition> definition,
                      PointAdmissionOperation admit)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            const auto& point = definition.get();
            if (const auto checked = point.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }
            const auto found = FindPoint(point.Id, point.Version);
            if (found)
            {
                return std::unexpected(make_error_code(EErrorCode::AlreadyExists));
            }
            if (found.error() != make_error_code(EErrorCode::NotFound))
            {
                return std::unexpected(found.error());
            }
            if (Points_.size() >= Limits_.MaxPoints || !HasSerial())
            {
                return std::unexpected(LimitError());
            }
            if (const auto allowed = Admit(admit, EPointAction::RegisterPoint, point, nullptr);
                !allowed)
            {
                return std::unexpected(allowed.error());
            }
            if (const auto checked = point.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }
            const auto serial = Next_;
            Points_.push_back({&point, serial});
            ++Next_;
            return PointHandle{Scope_, serial};
        }

        [[nodiscard]] TResult<PointHandle> FindPoint(const information::ExtensionPointId& id,
                                                     SVersion version) const noexcept
        {
            if (!id.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            const SPoint* match = nullptr;
            for (const auto& point : Points_)
            {
                if (const auto checked = point.Definition->CheckAssociations(); !checked)
                {
                    return std::unexpected(checked.error());
                }
                if (point.Definition->Id == id &&
                    information::VersionsEqual(point.Definition->Version, version))
                {
                    if (match != nullptr)
                    {
                        return std::unexpected(make_error_code(EErrorCode::Ambiguous));
                    }
                    match = &point;
                }
            }
            if (match == nullptr)
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }
            return PointHandle{Scope_, match->Serial};
        }

        [[nodiscard]] TResult<void> Associate(const PointHandle& handle,
                                              contributions::ContributionView contribution,
                                              contributions::EContributionAvailability availability,
                                              PointAdmissionOperation admit)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            if (!contributions::detail::IsValidContributionAvailability(availability))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            const auto binding = contributions::ContributionBinding::Create(
                (*point)->Definition->Contract, contribution);
            if (!binding)
            {
                return std::unexpected(binding.error());
            }
            const auto& descriptor = contribution.Descriptor();
            const auto found =
                FindAssociation(handle.Serial_, descriptor.Id(), descriptor.Version());
            if (!found)
            {
                return std::unexpected(found.error());
            }
            if (*found)
            {
                return std::unexpected(make_error_code(EErrorCode::AlreadyExists));
            }
            if (Associations_.size() >= Limits_.MaxAssociations || !HasSerial())
            {
                return std::unexpected(LimitError());
            }
            const contributions::SContributionRegistration proposed{contribution, availability};
            if (const auto allowed =
                    Admit(admit, EPointAction::Associate, *(*point)->Definition, &proposed);
                !allowed)
            {
                return allowed;
            }
            if (const auto checked = (*point)->Definition->CheckAssociations(); !checked)
            {
                return checked;
            }
            if (const auto checked = binding->CheckAssociations(); !checked)
            {
                return checked;
            }
            Associations_.push_back({handle.Serial_, Next_, proposed});
            ++Next_;
            return {};
        }

        [[nodiscard]] TResult<void>
        SetAvailability(const PointHandle& handle, const information::ContributionId& id,
                        SVersion version, contributions::EContributionAvailability availability,
                        PointAdmissionOperation admit)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            if (!contributions::detail::IsValidContributionAvailability(availability))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            const auto index = RequireAssociation(handle.Serial_, id, version);
            if (!index)
            {
                return std::unexpected(index.error());
            }
            auto& current = Associations_[*index].Registration;
            auto proposed = current;
            proposed.Availability = availability;
            if (const auto allowed =
                    Admit(admit, EPointAction::SetAvailability, *(*point)->Definition, &proposed);
                !allowed)
            {
                return allowed;
            }
            if (const auto checked = (*point)->Definition->CheckAssociations(); !checked)
            {
                return checked;
            }
            if (const auto checked = proposed.Contribution.CheckAssociations(); !checked)
            {
                return checked;
            }
            current.Availability = availability;
            return {};
        }

        [[nodiscard]] TResult<void> WithdrawAssociation(const PointHandle& handle,
                                                        const information::ContributionId& id,
                                                        SVersion version,
                                                        PointAdmissionOperation admit)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            const auto index = RequireAssociation(handle.Serial_, id, version);
            if (!index)
            {
                return std::unexpected(index.error());
            }
            if (const auto allowed =
                    Admit(admit, EPointAction::WithdrawAssociation, *(*point)->Definition,
                          &Associations_[*index].Registration);
                !allowed)
            {
                return allowed;
            }
            Associations_.erase(Associations_.begin() + static_cast<std::ptrdiff_t>(*index));
            return {};
        }

        [[nodiscard]] TResult<void> WithdrawPoint(const PointHandle& handle,
                                                  PointAdmissionOperation admit)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            for (const auto& association : Associations_)
            {
                if (association.Point == handle.Serial_)
                {
                    return std::unexpected(BusyError());
                }
            }
            if (const auto allowed =
                    Admit(admit, EPointAction::WithdrawPoint, *(*point)->Definition, nullptr);
                !allowed)
            {
                return allowed;
            }
            Points_.erase(Points_.begin() + (*point - Points_.data()));
            return {};
        }

        // Snapshot metadata only; no callback, activation or operational grant.
        [[nodiscard]] TResult<std::vector<contributions::SContributionRegistration>>
        Discover(const PointHandle& handle,
                 const contributions::SContributionQuery& query = {}) const
        {
            if (!contributions::detail::IsValidContributionQuery(query))
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            std::vector<contributions::SContributionRegistration> entries;
            for (const auto& association : Associations_)
            {
                if (association.Point != handle.Serial_)
                {
                    continue;
                }
                const auto& entry = association.Registration;
                if (const auto checked = contributions::detail::CheckResolutionCandidate(entry);
                    !checked)
                {
                    return std::unexpected(checked.error());
                }
                if (contributions::detail::MatchesContributionQuery(entry, query))
                {
                    entries.push_back(entry);
                }
            }
            return entries;
        }

        [[nodiscard]] TResult<PointBinding>
        Resolve(const PointHandle& handle, const information::ContributionId& id, SVersion version,
                const contributions::SContributionQuery& query = {},
                contributions::ResolutionPropertyAssessmentOperation assess = nullptr)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            const auto entries = Discover(handle);
            if (!entries)
            {
                return std::unexpected(entries.error());
            }
            const auto selected = contributions::ResolveExplicit(
                *entries, id, version, {(*point)->Definition->Contract, query, assess});
            if (!selected)
            {
                return std::unexpected(selected.error());
            }
            return Bind(handle, *(*point)->Definition, *selected);
        }

        [[nodiscard]] TResult<PointBinding>
        ResolveAutomatic(const PointHandle& handle,
                         const contributions::SContributionQuery& query = {},
                         contributions::ResolutionPropertyAssessmentOperation assess = nullptr,
                         contributions::ResolutionPreferenceOperation prefer = nullptr)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            const auto point = CheckPoint(handle);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            const auto entries = Discover(handle);
            if (!entries)
            {
                return std::unexpected(entries.error());
            }
            const auto selected = contributions::ResolveAutomatic(
                *entries, {(*point)->Definition->Contract, query, assess}, prefer);
            if (!selected)
            {
                return std::unexpected(selected.error());
            }
            return Bind(handle, *(*point)->Definition, *selected);
        }

        // Trusted typed adapter boundary. The operation must not escape the
        // binding or bypass specialized admission, effect or isolation checks.
        // All mutations, resolution and nested consumption on this scope are
        // refused during callbacks; exceptions release the guard.
        template <typename T, typename Operation>
        [[nodiscard]] TResult<T> Consume(const PointBinding& selected,
                                         PointAdmissionOperation admit, Operation&& operation)
        {
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            if (const auto checked = AdmitUse(selected, admit); !checked)
            {
                return std::unexpected(checked.error());
            }
            return std::forward<Operation>(operation)(selected.Binding_);
        }

        // A specialized adapter can require the exact expected point, not just
        // a structurally compatible contract at another point.
        template <typename T, typename Operation>
        [[nodiscard]] TResult<T> ConsumeAt(const PointHandle& point, const PointBinding& selected,
                                           PointAdmissionOperation admit, Operation&& operation)
        {
            if (point.Scope_ != Scope_ || point.Scope_ != selected.Point_.Scope_ ||
                point.Serial_ != selected.Point_.Serial_)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            if (Busy_)
            {
                return std::unexpected(BusyError());
            }
            const SGuard guard{Busy_};
            if (const auto checked = AdmitUse(selected, admit); !checked)
            {
                return std::unexpected(checked.error());
            }
            // The renewal callable is borrowed only for this operation. It
            // repeats point admission while the exact association is gated.
            const auto renew = [&]() { return AdmitUse(selected, admit); };
            return std::forward<Operation>(operation)(selected.Binding_, renew);
        }

        [[nodiscard]] invocation::InvocationResult
        Invoke(const PointBinding& selected, PointAdmissionOperation admit,
               const invocation::InvocationEndpoint& endpoint,
               contract::ArgumentSequenceView inputs, invocation::SInvocationPolicy policy = {})
        {
            auto result = Consume<invocation::InvocationResult>(
                selected, admit,
                [&](const contributions::ContributionBinding& binding)
                    -> TResult<invocation::InvocationResult>
                { return invocation::Invoke(binding, endpoint, inputs, policy); });
            if (!result)
            {
                return invocation::detail::InvocationFailure(
                    invocation::EInvocationPhase::Admission, result.error());
            }
            return std::move(*result);
        }

        [[nodiscard]] invocation::InvocationResult
        InvokeProtected(const PointBinding& selected, PointAdmissionOperation admit,
                        const invocation::ProtectedInvocationEndpoint& endpoint,
                        contract::ArgumentSequenceView inputs, authority::AuthorityScopeView scope,
                        invocation::SProtectedInvocationPolicy policy = {})
        {
            auto result = Consume<invocation::InvocationResult>(
                selected, admit,
                [&](const contributions::ContributionBinding& binding)
                    -> TResult<invocation::InvocationResult>
                { return invocation::InvokeProtected(binding, endpoint, inputs, scope, policy); });
            if (!result)
            {
                return invocation::detail::InvocationFailure(
                    invocation::EInvocationPhase::Admission, result.error());
            }
            return std::move(*result);
        }

    private:
        struct SPoint
        {
            const SPointDefinition* Definition;
            std::uint64_t Serial;
        };

        struct SAssociation
        {
            std::uint64_t Point;
            std::uint64_t Serial;
            contributions::SContributionRegistration Registration;
        };

        struct SGuard
        {
            explicit SGuard(bool& busy) noexcept : Busy(busy)
            {
                Busy = true;
            }
            SGuard(const SGuard&) = delete;
            SGuard& operator=(const SGuard&) = delete;
            ~SGuard()
            {
                Busy = false;
            }
            bool& Busy;
        };

        [[nodiscard]] static std::error_code BusyError() noexcept
        {
            return std::make_error_code(std::errc::device_or_resource_busy);
        }

        [[nodiscard]] static std::error_code LimitError() noexcept
        {
            return std::make_error_code(std::errc::value_too_large);
        }

        [[nodiscard]] bool HasSerial() const noexcept
        {
            return Next_ < std::numeric_limits<std::uint64_t>::max();
        }

        [[nodiscard]] static TResult<void>
        Admit(PointAdmissionOperation admit, EPointAction action, const SPointDefinition& point,
              const contributions::SContributionRegistration* entry)
        {
            if (admit == nullptr)
            {
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            }
            const auto result = admit(action, point, entry);
            if (!result)
            {
                return std::unexpected(result.error() ? result.error()
                                                      : make_error_code(EErrorCode::InvalidState));
            }
            return {};
        }

        [[nodiscard]] TResult<const SPoint*> CheckPoint(const PointHandle& handle) const noexcept
        {
            if (handle.Scope_ != Scope_)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            for (const auto& point : Points_)
            {
                if (point.Serial == handle.Serial_)
                {
                    if (const auto checked = point.Definition->CheckAssociations(); !checked)
                    {
                        return std::unexpected(checked.error());
                    }
                    return &point;
                }
            }
            return std::unexpected(make_error_code(EErrorCode::NotFound));
        }

        [[nodiscard]] TResult<std::optional<std::size_t>>
        FindAssociation(std::uint64_t point, const information::ContributionId& id,
                        SVersion version) const noexcept
        {
            if (!id.HasValue())
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }
            for (std::size_t i = 0; i < Associations_.size(); ++i)
            {
                const auto& association = Associations_[i];
                if (association.Point != point)
                {
                    continue;
                }
                const auto& entry = association.Registration;
                if (const auto checked = contributions::detail::CheckResolutionCandidate(entry);
                    !checked)
                {
                    return std::unexpected(checked.error());
                }
                const auto& descriptor = entry.Contribution.Descriptor();
                if (descriptor.Id() == id &&
                    information::VersionsEqual(descriptor.Version(), version))
                {
                    return std::optional<std::size_t>{i};
                }
            }
            return std::optional<std::size_t>{};
        }

        [[nodiscard]] TResult<std::size_t> RequireAssociation(std::uint64_t point,
                                                              const information::ContributionId& id,
                                                              SVersion version) const noexcept
        {
            const auto found = FindAssociation(point, id, version);
            if (!found)
            {
                return std::unexpected(found.error());
            }
            if (!*found)
            {
                return std::unexpected(make_error_code(EErrorCode::NotFound));
            }
            return **found;
        }

        [[nodiscard]] TResult<PointBinding>
        Bind(const PointHandle& handle, const SPointDefinition& definition,
             const contributions::SContributionRegistration& selected) const noexcept
        {
            const auto binding = contributions::ContributionBinding::Create(definition.Contract,
                                                                            selected.Contribution);
            if (!binding)
            {
                return std::unexpected(binding.error());
            }
            for (const auto& entry : Associations_)
            {
                if (entry.Point == handle.Serial_ &&
                    &entry.Registration.Contribution.Descriptor() ==
                        &selected.Contribution.Descriptor())
                {
                    return PointBinding{handle, entry.Serial, *binding};
                }
            }
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        [[nodiscard]] TResult<void> AdmitUse(const PointBinding& selected,
                                             PointAdmissionOperation admit) const
        {
            // Validate tokens before touching potentially retired borrowed metadata.
            const auto point = CheckPoint(selected.Point_);
            if (!point)
            {
                return std::unexpected(point.error());
            }
            for (const auto& association : Associations_)
            {
                if (association.Point != selected.Point_.Serial_ ||
                    association.Serial != selected.Serial_)
                {
                    continue;
                }
                const auto& entry = association.Registration;
                if (const auto checked = contributions::detail::CheckResolutionCandidate(entry);
                    !checked)
                {
                    return checked;
                }
                if (entry.Availability != contributions::EContributionAvailability::Available)
                {
                    return std::unexpected(
                        std::make_error_code(std::errc::operation_not_supported));
                }
                if (const auto checked = selected.Binding_.CheckAssociations(); !checked)
                {
                    return checked;
                }
                if (const auto allowed =
                        Admit(admit, EPointAction::Consume, *(*point)->Definition, &entry);
                    !allowed)
                {
                    return allowed;
                }
                if (const auto checked = (*point)->Definition->CheckAssociations(); !checked)
                {
                    return checked;
                }
                return selected.Binding_.CheckAssociations();
            }
            return std::unexpected(make_error_code(EErrorCode::NotFound));
        }

        SPointLimits Limits_;
        std::shared_ptr<const PointHandle::SScope> Scope_;
        std::vector<SPoint> Points_;
        std::vector<SAssociation> Associations_;
        std::uint64_t Next_ = 1;
        bool Busy_ = false;
    };
} // namespace ue::extension
