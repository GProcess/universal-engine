#include "Environment.hpp"

#include "CompositionSession.hpp"

#include <array>
#include <expected>
#include <system_error>
#include <utility>

namespace ue::host
{
    namespace
    {
        std::unexpected<invocation::SInvocationFailure> Refuse(std::error_code error) noexcept
        {
            return std::unexpected(invocation::SInvocationFailure{
                invocation::EInvocationPhase::Admission,
                error ? error : make_error_code(EErrorCode::InvalidState)});
        }
    } // namespace

    Environment::~Environment()
    {
        RetireAuthority();
        Catalog_.reset();
    }

    TResult<void> Environment::Start() noexcept
    {
        if (State_ != EEnvironmentState::Created)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        Catalog_.emplace();
        State_ = EEnvironmentState::Running;
        return {};
    }

    TResult<void> Environment::Stop() noexcept
    {
        if (State_ != EEnvironmentState::Running)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        RetireAuthority();
        Catalog_.reset();
        State_ = EEnvironmentState::Stopped;
        return {};
    }

    TResult<void> Environment::CheckContributionCapacity(std::size_t additional) const noexcept
    {
        if (State_ != EEnvironmentState::Running || !Catalog_)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        const auto count = Catalog_->Entries().size();
        if (count > Config_.MaxContributions() || additional > Config_.MaxContributions() - count)
        {
            return std::unexpected(std::make_error_code(std::errc::no_buffer_space));
        }

        return {};
    }

    Environment::SCallCleanup::~SCallCleanup()
    {
        Owner.RetireAuthority();
        Owner.State_ = Previous;
    }

    void Environment::RetireAuthority() noexcept
    {
        if (ActiveCompositionScopes_)
        {
            ActiveCompositionScopes_->Revoke();
            ActiveCompositionScopes_ = nullptr;
        }
        if (ActiveAuthority_)
        {
            static_cast<void>(ActiveAuthority_->Revoker.Revoke());
            ActiveAuthority_.reset();
        }
    }

    TResult<void> Environment::RevokeActiveAuthority() noexcept
    {
        if (State_ == EEnvironmentState::Invoking && ActiveCompositionScopes_)
        {
            ActiveCompositionScopes_->Revoke();
            return {};
        }
        if (State_ != EEnvironmentState::Invoking || !ActiveAuthority_)
        {
            return std::unexpected(make_error_code(EErrorCode::InvalidState));
        }

        return ActiveAuthority_->Revoker.Revoke();
    }

    invocation::InvocationResult
    Environment::Invoke(const contributions::ContributionBinding& binding,
                        const invocation::ProtectedInvocationEndpoint& endpoint,
                        contract::ArgumentSequenceView inputs,
                        std::optional<SApprovedEffect> approved,
                        invocation::SProtectedInvocationPolicy policy)
    {
        if (State_ != EEnvironmentState::Running)
        {
            return Refuse(make_error_code(EErrorCode::InvalidState));
        }

        const auto denied = std::make_error_code(std::errc::permission_denied);
        if (!approved || policy.Admit == nullptr ||
            std::chrono::steady_clock::now() >= approved->ExpiresAt)
        {
            return Refuse(denied);
        }

        if (const auto checked = endpoint.Effects().CheckBinding(binding); !checked)
        {
            return Refuse(checked.error());
        }

        State_ = EEnvironmentState::Invoking;
        const SCallCleanup cleanup{*this};
        if (const auto issued = Issue(endpoint.Effects(), *approved); !issued)
            return Refuse(issued.error());
        const std::array scope{std::cref(ActiveAuthority_->Grant)};

        // Exceptions retain their original semantics. The guard retires authority
        // and restores the host lifecycle on every return or exception.
        return invocation::InvokeProtected(binding, endpoint, inputs, scope, policy);
    }

    TResult<void> Environment::Issue(const authority::EffectBindings& bindings,
                                     const SApprovedEffect& approved)
    {
        const auto effects = bindings.Bindings();
        if (State_ != EEnvironmentState::Invoking || ActiveAuthority_ ||
            std::chrono::steady_clock::now() >= approved.ExpiresAt || effects.size() != 1 ||
            effects.front().Requirements.size() != 1 ||
            &effects.front().Operation.get() != &approved.Operation.get() ||
            &effects.front().Requirements.front().get() != &approved.Requirement.get())
            return std::unexpected(std::make_error_code(std::errc::permission_denied));

        auto issued = authority::SControlledAuthority::Issue(
            approved.Operation, approved.Requirement,
            {.DelegationDepth = 0, .ExpiresAt = approved.ExpiresAt});
        if (!issued)
            return std::unexpected(issued.error());
        ActiveAuthority_.emplace(std::move(*issued));
        return {};
    }
} // namespace ue::host
