#pragma once

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <expected>
#include <functional>
#include <span>
#include <system_error>

namespace ue::authority
{
    using AuthorityRequirementView =
        std::span<const std::reference_wrapper<const contract::ContractProperty>>;

    struct SEffectBinding
    {
        std::reference_wrapper<ProtectedOperation> Operation;
        AuthorityRequirementView Requirements;
    };

    using EffectBindingSequenceView = std::span<const SEffectBinding>;

    // Borrows exact definitions, operation associations and mapping arrays.
    // The host keeps these associations and arrays alive and stable.
    class EffectBindings final
    {
    public:
        EffectBindings(const EffectBindings&) noexcept = default;
        EffectBindings(EffectBindings&&) noexcept = default;
        EffectBindings& operator=(const EffectBindings&) = delete;
        EffectBindings& operator=(EffectBindings&&) = delete;

        [[nodiscard]] static TResult<EffectBindings>
        Create(contributions::ContributionView contribution,
               EffectBindingSequenceView bindings) noexcept
        {
            const EffectBindings mapping{contribution, bindings};

            if (const auto checked = mapping.CheckAssociations(); !checked)
            {
                return std::unexpected(checked.error());
            }

            return mapping;
        }

        [[nodiscard]] contributions::ContributionView Contribution() const noexcept
        {
            return Contribution_;
        }

        [[nodiscard]] EffectBindingSequenceView Bindings() const noexcept
        {
            return Bindings_;
        }

        // Structural checks execute no callback.
        [[nodiscard]] TResult<void> CheckAssociations() const noexcept
        {
            if (const auto checked = Contribution_.CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto offered = Contribution_.Contract();

            if (!offered)
            {
                return Unsupported();
            }

            if (const auto checked = contract::CompareContracts(*offered, *offered); !checked)
            {
                return std::unexpected(checked.error());
            }

            const auto* declarations = offered->Declarations();

            if (declarations == nullptr ||
                declarations->Coverage().Effects != contract::EDeclarationCoverage::Complete ||
                declarations->Coverage().Authority != contract::EDeclarationCoverage::Complete ||
                Bindings_.empty())
            {
                return Unsupported();
            }

            for (std::size_t i = 0; i < Bindings_.size(); ++i)
            {
                const auto& binding = Bindings_[i];
                const auto& operation = binding.Operation.get();

                if (const auto checked = operation.CheckAssociations(); !checked)
                {
                    return checked;
                }

                if (operation.Declarations() != declarations || binding.Requirements.empty())
                {
                    return Unsupported();
                }

                for (std::size_t j = 0; j < i; ++j)
                {
                    if (Bindings_[j].Operation.get().Effect() == operation.Effect())
                    {
                        return std::unexpected(make_error_code(EErrorCode::Ambiguous));
                    }
                }

                for (std::size_t j = 0; j < binding.Requirements.size(); ++j)
                {
                    const auto& requirement = binding.Requirements[j].get();

                    if (const auto checked = operation.CheckRequirement(requirement); !checked)
                    {
                        return checked;
                    }

                    for (std::size_t k = 0; k < j; ++k)
                    {
                        if (&binding.Requirements[k].get() == &requirement)
                        {
                            return std::unexpected(
                                std::make_error_code(std::errc::invalid_argument));
                        }
                    }
                }
            }

            for (const auto& property : declarations->Properties())
            {
                if (!property.HasValue())
                {
                    return std::unexpected(make_error_code(EErrorCode::InvalidState));
                }

                switch (property.Kind())
                {
                case contract::EContractPropertyKind::Effect:
                    if (!ContainsEffect(property))
                    {
                        return Unsupported();
                    }

                    break;
                case contract::EContractPropertyKind::AuthorityRequirement:
                    if (!ContainsRequirement(property))
                    {
                        return Unsupported();
                    }

                    break;
                case contract::EContractPropertyKind::Guarantee:
                    break;
                default:
                    return Unsupported();
                }
            }

            return {};
        }

        [[nodiscard]] TResult<void>
        CheckBinding(const contributions::ContributionBinding& binding) const noexcept
        {
            if (const auto checked = binding.CheckAssociations(); !checked)
            {
                return checked;
            }

            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            const auto selected = binding.Contribution();
            const auto offered = selected.Contract();
            const auto associated = Contribution_.Contract();

            if (&selected.Descriptor() != &Contribution_.Descriptor() ||
                &offered->Signature() != &associated->Signature() ||
                offered->Conditions() != associated->Conditions() ||
                offered->Declarations() != associated->Declarations())
            {
                return Unsupported();
            }

            return {};
        }

        // Require complete current coverage before every target observation.
        [[nodiscard]] TResult<void> CheckAuthority(AuthorityScopeView scope) const
        {
            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            if (const auto covered = CheckCoverage(scope); !covered)
            {
                return covered;
            }

            for (const auto& binding : Bindings_)
            {
                if (const auto checked = binding.Operation.get().CheckTarget(); !checked)
                {
                    return checked;
                }

                // A trusted observation may revoke authority reentrantly.
                if (const auto covered = CheckCoverage(scope); !covered)
                {
                    return covered;
                }
            }

            return {};
        }

        // Checks one exact mapped operation. No protected effect occurs.
        [[nodiscard]] TResult<void> CheckEffectAuthority(const ProtectedOperation& operation,
                                                         AuthorityScopeView scope) const
        {
            if (const auto checked = CheckAssociations(); !checked)
            {
                return checked;
            }

            for (const auto& binding : Bindings_)
            {
                if (&binding.Operation.get() != &operation)
                {
                    continue;
                }

                if (const auto covered = CheckGrants(binding, scope); !covered)
                {
                    return covered;
                }

                if (const auto checked = operation.CheckTarget(); !checked)
                {
                    return checked;
                }

                return CheckGrants(binding, scope);
            }

            return Unsupported();
        }

    private:
        EffectBindings(contributions::ContributionView contribution,
                       EffectBindingSequenceView bindings) noexcept
            : Contribution_(contribution), Bindings_(bindings)
        {
        }

        [[nodiscard]] static std::unexpected<std::error_code> Unsupported() noexcept
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        [[nodiscard]] bool ContainsEffect(const contract::ContractProperty& effect) const noexcept
        {
            for (const auto& binding : Bindings_)
            {
                if (binding.Operation.get().Effect() == &effect)
                {
                    return true;
                }
            }

            return false;
        }

        [[nodiscard]] bool
        ContainsRequirement(const contract::ContractProperty& requirement) const noexcept
        {
            for (const auto& binding : Bindings_)
            {
                for (const auto& associated : binding.Requirements)
                {
                    if (&associated.get() == &requirement)
                    {
                        return true;
                    }
                }
            }

            return false;
        }

        [[nodiscard]] static TResult<void> CheckGrants(const SEffectBinding& binding,
                                                       AuthorityScopeView scope) noexcept
        {
            for (const auto& requirement : binding.Requirements)
            {
                if (const auto covered = detail::CheckGrantCoverage(binding.Operation.get(),
                                                                    requirement.get(), scope);
                    !covered)
                {
                    return covered;
                }
            }

            return {};
        }

        [[nodiscard]] TResult<void> CheckCoverage(AuthorityScopeView scope) const noexcept
        {
            for (const auto& binding : Bindings_)
            {
                if (const auto covered = CheckGrants(binding, scope); !covered)
                {
                    return covered;
                }
            }

            return {};
        }

        contributions::ContributionView Contribution_;
        EffectBindingSequenceView Bindings_;
    };
} // namespace ue::authority
