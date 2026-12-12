#pragma once

#include <universal/result.hpp>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <vector>

namespace universal {

/// One lifecycle, from created to either stopped or failed. Terminal states are final.
enum class RuntimeState { created, starting, running, stopping, stopped, failed };
/// Running was published, or stop won and rollback succeeded.
enum class StartOutcome { running, stopped };
/// Only the first accepted request initiates shutdown. Repetition never resets the budget.
enum class StopRequestOutcome { accepted, already_requested, already_terminal };
/// Recoverable optional startup failure permits degraded operation. Cleanup remains required
/// for every successfully started component regardless of this setting.
enum class ComponentRequirement { essential, optional };

/// Instance policy fixed at construction. The timeout cannot force a blocking hook to return.
struct RuntimeOptions {
    /// Positive, exactly representable budget shared by cancellation and all cleanup.
    std::chrono::milliseconds shutdown_timeout{5000};
};

/// Borrow during stop only. All cleanup shares this absolute monotonic deadline.
struct ShutdownContext {
    /// Reaching this deadline never authorizes abandoning live resources.
    std::chrono::steady_clock::time_point deadline;
};

/// Allocation-free observation by value. Gives no admission or lifetime guarantee.
struct RuntimeSnapshot {
    RuntimeState state;
    bool stop_requested; ///< Explicit request only, independent of failure rollback.
    std::optional<ErrorCode> failure_code; ///< Present only in failed.
};

/// Owned cause paired with the original component position.
struct ComponentFailure {
    std::size_t index; ///< Zero-based position in the original composition.
    Error error;
};

/// Owned internal diagnostics for trusted callers, including any cause known during rollback.
struct RuntimeDiagnostics {
    std::optional<Error> terminal_error;
    std::optional<std::size_t> terminal_component_index;
    std::vector<ComponentFailure> optional_failures; ///< Startup failures in supplied order.
};

class Runtime;

/// Trusted in-process code. Every escaping exception guarantees the same safety as a returned
/// failure. The component must terminate if integrity is uncertain. Destruction must never throw.
class RuntimeComponent {
  public:
    virtual ~RuntimeComponent() = default;

    /// Structural constraint checked against the actual entry before any lifecycle hook.
    [[nodiscard]] virtual bool requires_essential() const noexcept {
        return false;
    }

    /// Undo partial work on failure. Return cancelled only for confirmed token cancellation.
    /// Scope callbacks to this call. They can run inline and must be short, nonblocking and
    /// nonthrowing, without cleanup or driver reentry.
    [[nodiscard]] virtual Result<void> start(std::stop_token token) = 0;

    /// Called once per successful start. Leave the component quiescent even on failure.
    [[nodiscard]] virtual Result<void> stop(const ShutdownContext& context) = 0;

  protected:
    /// Commit one action against stop acceptance. Use startup only inside start().
    /// A successful commit cannot be revoked. Components must drain committed work in stop().
    [[nodiscard]] bool commit_action(bool startup = false) const;

    /// Only for an essential start about to return failure. Opens the single shutdown budget
    /// before the component unwinds its own acquisitions.
    [[nodiscard]] ShutdownContext begin_rollback();

  private:
    friend class Runtime;
    Runtime* owner_{};
};

/// Transfer a non-null component and its startup requirement in initialization order.
struct RuntimeComponentEntry {
    std::unique_ptr<RuntimeComponent> component;
    ComponentRequirement requirement{ComponentRequirement::essential};
};

/// One synchronous lifecycle. Serialize start, wait and finish, including across thread handoffs.
/// Overlap and invalid transitions return invalid_state. Requests and observations may race them.
class Runtime final {
  public:
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    Runtime(Runtime&&) = delete;
    Runtime& operator=(Runtime&&) = delete;

    /// End all concurrent access first. Outstanding shutdown runs synchronously and may block.
    ~Runtime() noexcept;

    /// Start in order. If interrupted, unwind before returning stopped or the first failure.
    [[nodiscard]] Result<StartOutcome> start();

    /// Close admission and notify the driver. May run callbacks inline without awaiting cleanup.
    [[nodiscard]] StopRequestOutcome request_stop();

    /// Reject created and starting. Block only while running, retaining driver ownership.
    [[nodiscard]] Result<RuntimeSnapshot> wait_for_stop_request();

    /// Complete requested shutdown or return the existing terminal result.
    /// Requires a prior request while running. Cleanup runs once in reverse startup order.
    /// Expiry yields timeout unless an earlier failure wins. Failed stays failed.
    [[nodiscard]] Result<void> finish_stop();

    /// Coherent point-in-time observation with no guarantee of future state.
    [[nodiscard]] RuntimeSnapshot snapshot() const;

    /// Copy on demand. On resource_exhausted, the retained data remains available for retry.
    [[nodiscard]] Result<RuntimeDiagnostics> diagnostics() const;

  private:
    friend class RuntimeComponent;
    friend Result<std::unique_ptr<Runtime>> make_runtime(RuntimeOptions,
                                                         std::vector<RuntimeComponentEntry>);
    Runtime(std::chrono::steady_clock::duration budget,
            std::vector<RuntimeComponentEntry>& entries);

    // All helpers enter and leave with the state mutex held.
    RuntimeSnapshot snapshot_locked() const;
    void begin_shutdown();
    void record_failure(Error error, std::optional<std::size_t> index);
    void check_deadline();
    Result<void> cleanup(std::unique_lock<std::mutex>& lock);

    mutable std::mutex mutex_;
    std::condition_variable changed_;
    RuntimeState state_{RuntimeState::created};
    bool driver_active_{};
    bool stop_requested_{};
    bool dispatching_{};
    std::stop_source source_;
    const std::chrono::steady_clock::duration budget_;
    ShutdownContext shutdown_{};
    RuntimeDiagnostics diagnostics_;
    std::vector<std::size_t> started_;
    std::vector<RuntimeComponentEntry> entries_;
};

/// Transfer ordered ownership without starting. Empty is valid. Null components, unknown
/// requirements and invalid budgets give invalid_argument. Allocation failure gives
/// resource_exhausted. Failure releases ownership without calling lifecycle hooks.
/// An optional entry requiring essential startup is invalid. Synchronization setup
/// failure gives internal_error. Trust and authorize components before transfer.
[[nodiscard]] Result<std::unique_ptr<Runtime>>
make_runtime(RuntimeOptions options, std::vector<RuntimeComponentEntry> components);

} // namespace universal
