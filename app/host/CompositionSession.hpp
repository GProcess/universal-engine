#pragma once

#include "CompositionExecution.hpp"

namespace ue::host
{
    // One stable binding per leaf, with either a tracked native lease or a
    // session borrow held by the enclosing discovery visitor.
    struct SLeasedCompositionLeaf
    {
        SLeasedCompositionLeaf(SSelectedLeaf selected, extension::ContributionLease lease,
                               contributions::ContributionBinding binding)
            : Selected(selected), Lease(std::move(lease)), Binding(binding)
        {
        }

        SLeasedCompositionLeaf(SSelectedLeaf selected, process::ExternalSession& session,
                               contributions::ContributionBinding binding)
            : Selected(selected), Binding(binding), External(&session)
        {
        }

        SSelectedLeaf Selected;
        std::optional<extension::ContributionLease> Lease;
        contributions::ContributionBinding Binding;
        process::ExternalSession* External = nullptr;
    };

    using CompositionLeases = std::vector<std::unique_ptr<SLeasedCompositionLeaf>>;

    [[nodiscard]] TResult<CompositionLeases>
    AcquireCompositionLeases(Discovery& session, const SPlanSelection& selection,
                             const SDeadline* deadline = nullptr) noexcept;

    // Separate grants per executable call site, never captured in endpoints.
    // Destroy before the borrowed endpoint and operation owners.
    class CompositionScopes final
    {
    public:
        CompositionScopes() = default;
        CompositionScopes(const CompositionScopes&) = delete;
        CompositionScopes& operator=(const CompositionScopes&) = delete;
        ~CompositionScopes()
        {
            Revoke();
        }

        [[nodiscard]] std::span<const composition::ComposedScope> Views() const& noexcept
        {
            return Views_;
        }

        std::span<const composition::ComposedScope> Views() const&& = delete;

        void Revoke() noexcept;

    private:
        friend class ScopeCompiler;
        using GrantReference = std::reference_wrapper<const authority::AuthorityGrant>;

        struct SSite
        {
            explicit SSite(std::size_t nodes) : Views(nodes), Grants(nodes)
            {
                References.reserve(nodes);
            }

            std::vector<authority::AuthorityScopeView> Views;
            std::vector<std::optional<authority::SControlledAuthority>> Grants;
            std::vector<GrantReference> References;
        };

        // Empty predicate scope and structurally sized zero-budget body scopes.
        std::array<authority::AuthorityScopeView, MaximumPlanNodes> Empty_{};
        std::vector<std::unique_ptr<SSite>> Sites_;
        std::vector<composition::ComposedScope> Views_;
    };

    [[nodiscard]] TResult<std::unique_ptr<CompositionScopes>>
    IssueCompositionScopes(const SCompositionPlan& plan, const SPlanSelection& selection,
                           std::span<const SExecutionLeaf> leaves,
                           const ExecutableComposition& executable, const SInvocationPolicy& policy,
                           SDeadline deadline) noexcept;
} // namespace ue::host
