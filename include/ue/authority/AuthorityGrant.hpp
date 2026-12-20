#pragma once

#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/foundation/Result.hpp>

#include <expected>
#include <functional>
#include <span>
#include <system_error>
#include <utility>

namespace ue::authority
{
    // A held grant borrows an exact stable operation and requirement.
    // Host issuance is a trusted contract, not authentication.
    class AuthorityGrant final
    {
    public:
        AuthorityGrant() noexcept = default;

        AuthorityGrant(const AuthorityGrant&) = delete;
        AuthorityGrant& operator=(const AuthorityGrant&) = delete;

        AuthorityGrant(AuthorityGrant&& other) noexcept
            : Operation_(std::exchange(other.Operation_, nullptr)),
              Requirement_(std::exchange(other.Requirement_, nullptr))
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

        // Presence is not a guarantee of current target validity.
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

    private:
        AuthorityGrant(const ProtectedOperation& operation,
                       const contract::ContractProperty& requirement) noexcept
            : Operation_(&operation), Requirement_(&requirement)
        {
        }

        const ProtectedOperation* Operation_ = nullptr;
        const contract::ContractProperty* Requirement_ = nullptr;
    };

    using AuthorityScopeView = std::span<const std::reference_wrapper<const AuthorityGrant>>;

    // A matching held grant is required before observing target validity.
    // This is a current check, not a reusable authorization ticket.
    [[nodiscard]] inline TResult<void> CheckAuthority(const ProtectedOperation& operation,
                                                      const contract::ContractProperty& requirement,
                                                      AuthorityScopeView scope)
    {
        if (const auto checked = operation.CheckRequirement(requirement); !checked)
        {
            return checked;
        }

        for (const auto& grant : scope)
        {
            if (grant.get().Matches(operation, requirement))
            {
                return operation.CheckTarget();
            }
        }

        return std::unexpected(std::make_error_code(std::errc::permission_denied));
    }
} // namespace ue::authority
