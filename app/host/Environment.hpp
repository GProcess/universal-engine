#pragma once

#include "Configuration.hpp"

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <chrono>
#include <functional>
#include <optional>

namespace ue::host
{
    enum class EEnvironmentState
    {
        Created,
        Running,
        Invoking,
        Discovering,
        Stopped
    };

    // Only trusted host code creates a permit; no configuration grants authority.
    struct SApprovedEffect
    {
        std::reference_wrapper<const authority::ProtectedOperation> Operation;
        std::reference_wrapper<const contract::ContractProperty> Requirement;
        std::chrono::steady_clock::time_point ExpiresAt;
    };

    class CompositionScopes;

    // Private application assembly, synchronous and externally synchronized.
    // Resource owners and referenced definitions must outlive each call.
    class Environment final
    {
    public:
        explicit Environment(Configuration config = {}) noexcept : Config_(config)
        {
        }

        Environment(const Environment&) = delete;
        Environment(Environment&&) = delete;
        Environment& operator=(const Environment&) = delete;
        Environment& operator=(Environment&&) = delete;
        ~Environment();

        [[nodiscard]] EEnvironmentState State() const noexcept
        {
            return State_;
        }

        [[nodiscard]] TResult<void> Start() noexcept;
        [[nodiscard]] TResult<void> Stop() noexcept;
        [[nodiscard]] TResult<void>
        CheckContributionCapacity(std::size_t additional) const noexcept;

        [[nodiscard]] invocation::InvocationResult
        Invoke(const contributions::ContributionBinding& binding,
               const invocation::ProtectedInvocationEndpoint& endpoint,
               contract::ArgumentSequenceView inputs, std::optional<SApprovedEffect> approved,
               invocation::SProtectedInvocationPolicy policy = {});

        [[nodiscard]] TResult<void> RevokeActiveAuthority() noexcept;

    private:
        friend class Discovery;
        friend class Invocation;
        friend class CompositionRun;
        TResult<void> Issue(const authority::EffectBindings& bindings,
                            const SApprovedEffect& approved);
        struct SCallCleanup
        {
            Environment& Owner;
            EEnvironmentState Previous = EEnvironmentState::Running;
            ~SCallCleanup();
        };

        void RetireAuthority() noexcept;

        const Configuration Config_;
        EEnvironmentState State_ = EEnvironmentState::Created;
        std::optional<contributions::ContributionCatalog> Catalog_;
        std::optional<authority::SControlledAuthority> ActiveAuthority_;
        CompositionScopes* ActiveCompositionScopes_ = nullptr;
    };
} // namespace ue::host
