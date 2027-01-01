#pragma once

#include <ue/foundation/Result.hpp>

#include <concepts>
#include <exception>
#include <memory>
#include <utility>

namespace ue::development::detail
{
    // The host provisions and owns this slot before native creation. The
    // operation borrows exclusive access; the native state never leaves the
    // host's storage during abandonment. Externally serialized, non-reentrant.
    // Host lifetime must encompass every lease and all unresolved recovery.
    template <typename State>
        requires requires(State& state) {
            { state.CanRelease() } noexcept -> std::same_as<bool>;
            { state.OnAbandon() } noexcept -> std::same_as<void>;
        }
    class ToolRecoverySlot final
    {
    public:
        class Lease final
        {
        public:
            Lease(const Lease&) = delete;
            Lease& operator=(const Lease&) = delete;
            Lease& operator=(Lease&&) = delete;
            Lease(Lease&& other) noexcept : Owner_(std::exchange(other.Owner_, nullptr))
            {
            }
            ~Lease()
            {
                if (Owner_)
                    Owner_->Drop();
            }

            [[nodiscard]] State* Get() const& noexcept
            {
                return Owner_ ? Owner_->State_.get() : nullptr;
            }
            State* Get() const&& = delete;

            // The caller has collected any required receipt before releasing.
            // Native completion evidence, not a stop request, permits release.
            [[nodiscard]] TResult<void> ReleaseCollected() noexcept
            {
                if (!Owner_)
                    return std::unexpected(std::make_error_code(std::errc::invalid_argument));
                if (!Owner_->State_->CanRelease())
                    return std::unexpected(
                        std::make_error_code(std::errc::device_or_resource_busy));
                auto* owner = std::exchange(Owner_, nullptr);
                owner->State_.reset();
                owner->Borrowed_ = false;
                return {};
            }

        private:
            friend class ToolRecoverySlot;
            explicit Lease(ToolRecoverySlot* owner) noexcept : Owner_(owner)
            {
            }
            ToolRecoverySlot* Owner_ = nullptr;
        };

        ToolRecoverySlot() = default;
        ToolRecoverySlot(const ToolRecoverySlot&) = delete;
        ToolRecoverySlot& operator=(const ToolRecoverySlot&) = delete;
        ToolRecoverySlot(ToolRecoverySlot&&) = delete;
        ToolRecoverySlot& operator=(ToolRecoverySlot&&) = delete;
        ~ToolRecoverySlot()
        {
            // Host shutdown must explicitly settle recovery before destruction.
            if (State_ || Borrowed_)
            {
                if (State_ && !State_->CanRelease())
                    State_->OnAbandon();
                std::terminate();
            }
        }

        // The incoming state is allocated and has no native execution effects
        // yet. Refusal leaves it with the caller. No allocation occurs here.
        [[nodiscard]] TResult<Lease> Reserve(std::unique_ptr<State>&& state) noexcept
        {
            if (!state)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            if (State_ || Borrowed_)
                return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
            State_ = std::move(state);
            Borrowed_ = true;
            return Lease{this};
        }

        [[nodiscard]] bool HasPendingRecovery() const noexcept
        {
            return State_ && !Borrowed_;
        }
        [[nodiscard]] bool Occupied() const noexcept
        {
            return State_ != nullptr;
        }

        [[nodiscard]] TResult<Lease> Recover() noexcept
        {
            if (!HasPendingRecovery())
                return std::unexpected(std::make_error_code(std::errc::operation_not_permitted));
            Borrowed_ = true;
            return Lease{this};
        }

    private:
        void Drop() noexcept
        {
            if (State_->CanRelease())
                State_.reset();
            else
                State_->OnAbandon(); // Idempotent stop request; preserve any error in State.
            Borrowed_ = false;
        }

        std::unique_ptr<State> State_;
        bool Borrowed_ = false;
    };
} // namespace ue::development::detail
