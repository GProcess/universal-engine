#pragma once

#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <chrono>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <system_error>
#include <utility>

namespace ue::authority
{
    inline constexpr std::size_t MaxAuthorityDelegationDepth = 64;

    struct SAuthorityRestrictions
    {
        std::size_t DelegationDepth = 0;
        std::optional<std::chrono::steady_clock::time_point> ExpiresAt{};
    };

    class AuthorityRevoker;
    struct SControlledAuthority;

    // A held grant borrows an exact stable operation and requirement.
    // Host issuance is a trusted contract, not authentication.
    class AuthorityGrant final
    {
    private:
        struct SControlledState
        {
            SControlledState(const ProtectedOperation& operation,
                             const contract::ContractProperty& requirement,
                             SAuthorityRestrictions restrictions,
                             std::shared_ptr<const SControlledState> parent) noexcept
                : Operation(&operation), Requirement(&requirement), Restrictions(restrictions),
                  Parent(std::move(parent))
            {
            }

            const ProtectedOperation* const Operation;
            const contract::ContractProperty* const Requirement;
            const SAuthorityRestrictions Restrictions;
            const std::shared_ptr<const SControlledState> Parent;
            bool Revoked = false;
        };

        friend class AuthorityRevoker;
        friend struct SControlledAuthority;

    public:
        AuthorityGrant() noexcept = default;

        AuthorityGrant(const AuthorityGrant&) = delete;
        AuthorityGrant& operator=(const AuthorityGrant&) = delete;

        AuthorityGrant(AuthorityGrant&& other) noexcept
            : Operation_(std::exchange(other.Operation_, nullptr)),
              Requirement_(std::exchange(other.Requirement_, nullptr)),
              State_(std::move(other.State_))
        {
        }

        AuthorityGrant& operator=(AuthorityGrant&&) = delete;

        [[nodiscard]] static TResult<AuthorityGrant>
        Issue(std::reference_wrapper<const ProtectedOperation> operation,
              std::reference_wrapper<const contract::ContractProperty> requirement)
        {
            if (const auto checked = operation.get().CheckRequirement(requirement.get()); !checked)
            {
                return std::unexpected(checked.error());
            }

            if (const auto checked = operation.get().CheckTarget(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return AuthorityGrant{operation.get(), requirement.get()};
        }

        // Presence is not a guarantee of current eligibility or target validity.
        [[nodiscard]] bool HasValue() const noexcept
        {
            return Operation_ != nullptr;
        }

        // Exact association comparison only, not an authorization decision.
        [[nodiscard]] bool Matches(const ProtectedOperation& operation,
                                   const contract::ContractProperty& requirement) const noexcept
        {
            return Operation_ == &operation && Requirement_ == &requirement;
        }

        // Restrictions are descriptive only; reading them does not grant authority.
        [[nodiscard]] std::optional<SAuthorityRestrictions> Restrictions() const noexcept
        {
            if (!State_)
            {
                return std::nullopt;
            }

            return State_->Restrictions;
        }

        // Pure eligibility check. Does not observe or execute the target.
        [[nodiscard]] bool
        IsApplicable(const ProtectedOperation& operation,
                     const contract::ContractProperty& requirement) const noexcept
        {
            if (!Matches(operation, requirement))
            {
                return false;
            }

            std::optional<std::chrono::steady_clock::time_point> now;

            for (const auto* node = State_.get(); node != nullptr; node = node->Parent.get())
            {
                if (node->Revoked || node->Operation != &operation ||
                    node->Requirement != &requirement)
                {
                    return false;
                }

                if (node->Restrictions.ExpiresAt)
                {
                    if (!now)
                    {
                        now = std::chrono::steady_clock::now();
                    }

                    if (*now >= *node->Restrictions.ExpiresAt)
                    {
                        return false;
                    }
                }
            }

            return true;
        }

    private:
        AuthorityGrant(const ProtectedOperation& operation,
                       const contract::ContractProperty& requirement) noexcept
            : Operation_(&operation), Requirement_(&requirement)
        {
        }

        const ProtectedOperation* Operation_ = nullptr;
        const contract::ContractProperty* Requirement_ = nullptr;
        std::shared_ptr<SControlledState> State_;
    };

    // Separate control capability. Destruction does not revoke.
    // Access to shared state requires external synchronization.
    class AuthorityRevoker final
    {
    public:
        AuthorityRevoker() noexcept = default;

        AuthorityRevoker(const AuthorityRevoker&) = delete;
        AuthorityRevoker& operator=(const AuthorityRevoker&) = delete;
        AuthorityRevoker(AuthorityRevoker&&) noexcept = default;
        AuthorityRevoker& operator=(AuthorityRevoker&&) = delete;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return State_ != nullptr;
        }

        [[nodiscard]] TResult<void> Revoke() noexcept
        {
            if (!State_)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            State_->Revoked = true;
            return {};
        }

    private:
        friend struct SControlledAuthority;

        explicit AuthorityRevoker(std::shared_ptr<AuthorityGrant::SControlledState> state) noexcept
            : State_(std::move(state))
        {
        }

        std::shared_ptr<AuthorityGrant::SControlledState> State_;
    };

    // Trusted controlled root issuance. Neither capability owns the target.
    struct SControlledAuthority
    {
        AuthorityGrant Grant;
        AuthorityRevoker Revoker;

        [[nodiscard]] static TResult<SControlledAuthority>
        Issue(std::reference_wrapper<const ProtectedOperation> operation,
              std::reference_wrapper<const contract::ContractProperty> requirement,
              SAuthorityRestrictions restrictions = {})
        {
            if (restrictions.DelegationDepth > MaxAuthorityDelegationDepth)
            {
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            }

            auto grant = AuthorityGrant::Issue(operation, requirement);

            if (!grant)
            {
                return std::unexpected(grant.error());
            }

            return Make(std::move(*grant), restrictions, {});
        }

        // Derivation cannot change the exact association or increase authority.
        // No target callback is required to derive a restricted held grant.
        [[nodiscard]] static TResult<SControlledAuthority>
        Delegate(const AuthorityGrant& parent, SAuthorityRestrictions restrictions = {})
        {
            const auto denied = std::make_error_code(std::errc::permission_denied);

            if (!parent.State_)
            {
                return std::unexpected(denied);
            }

            const auto& operation = *parent.Operation_;
            const auto& requirement = *parent.Requirement_;

            if (const auto checked = operation.CheckRequirement(requirement); !checked)
            {
                return std::unexpected(checked.error());
            }

            if (!parent.IsApplicable(operation, requirement))
            {
                return std::unexpected(denied);
            }

            const auto& inherited = parent.State_->Restrictions;

            if (inherited.DelegationDepth == 0 ||
                restrictions.DelegationDepth > inherited.DelegationDepth - 1)
            {
                return std::unexpected(denied);
            }

            if (!restrictions.ExpiresAt)
            {
                restrictions.ExpiresAt = inherited.ExpiresAt;
            }
            else if (inherited.ExpiresAt && *restrictions.ExpiresAt > *inherited.ExpiresAt)
            {
                return std::unexpected(denied);
            }

            return Make(AuthorityGrant{operation, requirement}, restrictions, parent.State_);
        }

    private:
        [[nodiscard]] static SControlledAuthority
        Make(AuthorityGrant grant, SAuthorityRestrictions restrictions,
             std::shared_ptr<const AuthorityGrant::SControlledState> parent)
        {
            auto state = std::make_shared<AuthorityGrant::SControlledState>(
                *grant.Operation_, *grant.Requirement_, restrictions, std::move(parent));

            grant.State_ = state;

            return SControlledAuthority{std::move(grant), AuthorityRevoker{std::move(state)}};
        }
    };

    using AuthorityScopeView = std::span<const std::reference_wrapper<const AuthorityGrant>>;

    namespace detail
    {
        // Pure coverage check, without observing the target.
        [[nodiscard]] inline TResult<void>
        CheckGrantCoverage(const ProtectedOperation& operation,
                           const contract::ContractProperty& requirement,
                           AuthorityScopeView scope) noexcept
        {
            for (const auto& grant : scope)
            {
                if (grant.get().IsApplicable(operation, requirement))
                {
                    return {};
                }
            }

            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }
    } // namespace detail

    // A current check, not a reusable authorization ticket.
    [[nodiscard]] inline TResult<void> CheckAuthority(const ProtectedOperation& operation,
                                                      const contract::ContractProperty& requirement,
                                                      AuthorityScopeView scope)
    {
        if (const auto checked = operation.CheckRequirement(requirement); !checked)
        {
            return checked;
        }

        if (const auto covered = detail::CheckGrantCoverage(operation, requirement, scope);
            !covered)
        {
            return covered;
        }

        if (const auto checked = operation.CheckTarget(); !checked)
        {
            return checked;
        }

        return detail::CheckGrantCoverage(operation, requirement, scope);
    }
} // namespace ue::authority
