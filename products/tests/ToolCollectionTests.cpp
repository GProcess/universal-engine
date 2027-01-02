#include "../development/src/ToolCollection.hpp"
#include "../development/src/ToolOutput.hpp"
#include "../development/src/ToolRecoverySlot.hpp"

#include <array>
#include <cstdlib>

#if defined(UE_ALLOCATION_FAILURE_INJECTION)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue::development;
    using namespace ue::development::detail;

    struct SStream
    {
        std::array<std::byte, 2> Storage{};
        OutputCapture Capture{Storage, 8};
        bool Eof = true;
        bool Incomplete = false;
    };

    struct SState
    {
        bool Complete = false;
        bool CanRelease() const noexcept
        {
            return Complete;
        }
        void OnAbandon() noexcept
        {
        }
        bool Created() const noexcept
        {
            return true;
        }
        bool MayHaveRun() const noexcept
        {
            return true;
        }
        bool CleanupExpired() const noexcept
        {
            return true;
        }
        bool ExecStatusIncomplete() const noexcept
        {
            return true;
        }
        std::optional<int> ExitCode() const noexcept
        {
            return {};
        }
        std::optional<int> Signal() const noexcept
        {
            return 9;
        }
        EToolStopCause StopCause() const noexcept
        {
            return EToolStopCause::Requested;
        }
        std::error_code LaunchError() const noexcept
        {
            return {};
        }
        std::error_code StopError() const noexcept
        {
            return {};
        }
        std::error_code ObservationError() const noexcept
        {
            return std::make_error_code(std::errc::io_error);
        }
        const SStream& Stdout() const noexcept
        {
            return Out;
        }
        const SStream& Stderr() const noexcept
        {
            return Err;
        }
        SStream Out;
        SStream Err;
    };
} // namespace

int main()
{
    ToolRecoverySlot<SState> slot;
    auto state = std::make_unique<SState>();
    const std::array bytes{std::byte{1}, std::byte{0}, std::byte{2}};
    if (state->Out.Capture.Observe(bytes) != EOutputObservation::WithinBudget ||
        state->Err.Capture.Observe(std::span{bytes}.first<1>()) != EOutputObservation::WithinBudget)
        return EXIT_FAILURE;
    state->Err.Eof = false;
    state->Err.Incomplete = true;
    auto lease = slot.Reserve(std::move(state));
    if (!lease)
        return EXIT_FAILURE;
    const auto pending = CollectToolResult(*lease);
    bool ok = !pending && pending.error() == std::errc::device_or_resource_busy && slot.Occupied();
    lease->Get()->Complete = true;
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    // The two nonempty retained prefixes each allocate. Fail each actual
    // allocation and require the original completed lease to survive.
    const auto* original = lease->Get();
    for (std::uint64_t attempt = 1; attempt <= 2; ++attempt)
    {
        ue::benchmarks::SAllocationStats failure{};
        failure.FailOnAttempt = attempt;
        {
            const ue::benchmarks::AllocationScope scope{failure};
            const auto failed = CollectToolResult(*lease);
            ok &= !failed && failed.error() == std::errc::not_enough_memory;
        }
        ok &= failure.Attempts == attempt && failure.InjectedFailures == 1 &&
              failure.Allocations == failure.Deallocations && slot.Occupied() &&
              lease->Get() == original;
        if (!lease->Get())
            return EXIT_FAILURE;
        ok &=
            lease->Get()->Out.Capture.Observed() == 3 && lease->Get()->Err.Capture.Observed() == 1;
    }
#endif
    const auto result = CollectToolResult(*lease);
    ok &= result && !slot.Occupied() && !lease->Get() && !result->ExitCode && result->Signal == 9 &&
          result->MayHaveRun && result->CleanupExpired && result->NativeStatusIncomplete &&
          result->StopCause == EToolStopCause::Requested &&
          result->ObservationError == std::errc::io_error && result->Stdout.Observed == 3 &&
          result->Stdout.Truncated && !result->Stdout.Incomplete &&
          result->Stdout.Retained == std::vector<std::byte>{std::byte{1}, std::byte{0}} &&
          result->Stderr.Observed == 1 && !result->Stderr.Truncated && result->Stderr.Incomplete &&
          result->Stderr.Retained == std::vector<std::byte>{std::byte{1}};
    ok &= !CollectToolResult(*lease);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
