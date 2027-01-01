#include "../development/src/ToolRecoverySlot.hpp"

#include <cstdlib>
#include <iostream>
#include <type_traits>

namespace
{
    struct SObservation
    {
        unsigned Abandoned = 0;
        unsigned Destroyed = 0;
    };

    struct SState
    {
        explicit SState(SObservation& observation) noexcept : Observation(observation)
        {
        }
        ~SState()
        {
            ++Observation.Destroyed;
        }
        bool CanRelease() const noexcept
        {
            return Complete;
        }
        void OnAbandon() noexcept
        {
            ++Observation.Abandoned;
        }
        SObservation& Observation;
        bool Complete = false;
    };

    using Slot = ue::development::detail::ToolRecoverySlot<SState>;
    static_assert(!std::is_move_constructible_v<Slot>);
    static_assert(!std::is_copy_constructible_v<Slot::Lease>);
    static_assert(std::is_nothrow_move_constructible_v<Slot::Lease>);

    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }
} // namespace

int main()
{
    SObservation observation;
    Slot slot;
    bool ok = Check(!slot.Recover() && !slot.Reserve(nullptr), "empty and null refusal");
    auto state = std::make_unique<SState>(observation);
    const auto* identity = state.get();
    {
        auto reserved = slot.Reserve(std::move(state));
        if (!reserved)
            return EXIT_FAILURE;
        ok &= Check(!state && slot.Occupied() && !slot.HasPendingRecovery() && !slot.Recover(),
                    "exclusive host reservation");
        auto competing = std::make_unique<SState>(observation);
        ok &= Check(!slot.Reserve(std::move(competing)) && competing != nullptr,
                    "occupied slot preserves caller state");
        auto lease = std::move(*reserved);
        ok &= Check(!reserved->Get() && lease.Get() == identity, "move preserves identity");
        ok &= Check(!lease.ReleaseCollected(), "incomplete operation cannot release ownership");
    }
    ok &= Check(slot.HasPendingRecovery() && observation.Abandoned == 1 &&
                    observation.Destroyed == 1,
                "abandonment retains unfinished native state at original address");
    {
        auto recovery = slot.Recover();
        if (!recovery)
            return EXIT_FAILURE;
        ok &= Check(recovery->Get() == identity && !slot.Recover(), "exclusive recovery lease");
        ok &= Check(!recovery->ReleaseCollected(), "failed recovery retains state");
    }
    ok &= Check(slot.HasPendingRecovery() && observation.Abandoned == 2,
                "unfinished recovery remains accessible");
    auto recovery = slot.Recover();
    if (!recovery)
        return EXIT_FAILURE;
    recovery->Get()->Complete = true;
    ok &= Check(recovery->ReleaseCollected().has_value() && !slot.Occupied() &&
                    !recovery->Get() && observation.Destroyed == 2,
                "confirmed collection releases ownership exactly once");
    {
        auto complete = std::make_unique<SState>(observation);
        complete->Complete = true;
        auto reserved = slot.Reserve(std::move(complete));
        if (!reserved)
            return EXIT_FAILURE;
    }
    ok &= Check(!slot.Occupied() && observation.Destroyed == 3 && observation.Abandoned == 2,
                "already complete abandonment releases without stop request");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
