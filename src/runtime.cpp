#include <universal/runtime.hpp>

#include "runtime_time.hpp"

#include <algorithm>
#include <expected>
#include <new>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace universal {
namespace {

using runtime_detail::Clock;

struct HookResult {
    Result<void> result;
    bool threw = false;
};

// Only trusted hooks with the documented rollback/quiescence guarantee may cross this boundary.
// A component unable to guarantee integrity must terminate before unwinding into the runtime.
template <typename Hook> HookResult invoke_component(Hook hook) noexcept {
    try {
        return {hook()};
    } catch (const std::bad_alloc&) {
        return {std::unexpected{Error{ErrorCode::resource_exhausted}}, true};
    } catch (...) {
        return {std::unexpected{Error{ErrorCode::internal_error}}, true};
    }
}

std::unexpected<Error> copy_failure(const Error& error) {
    try {
        return std::unexpected{error};
    } catch (const std::bad_alloc&) {
        return std::unexpected{Error{error.code(), error.native_error()}};
    }
}

} // namespace

Result<std::unique_ptr<Runtime>> make_runtime(RuntimeOptions options,
                                              std::vector<RuntimeComponentEntry> components) {
    const auto budget = runtime_detail::budget_for(options.shutdown_timeout);
    if (!budget || std::ranges::any_of(components, [](const auto& entry) {
            return !entry.component || (entry.requirement != ComponentRequirement::essential &&
                                        (entry.requirement != ComponentRequirement::optional ||
                                         entry.component->requires_essential()));
        })) {
        return std::unexpected{Error{ErrorCode::invalid_argument}};
    }

    try {
        return std::unique_ptr<Runtime>{new Runtime{*budget, components}};
    } catch (const std::bad_alloc&) {
        return std::unexpected{Error{ErrorCode::resource_exhausted}};
    } catch (const std::length_error&) {
        return std::unexpected{Error{ErrorCode::resource_exhausted}};
    } catch (const std::system_error&) {
        // Synchronization primitives could not be initialized. No hook has run.
        return std::unexpected{Error{ErrorCode::internal_error}};
    }
}

Runtime::Runtime(Clock::duration budget, std::vector<RuntimeComponentEntry>& entries)
    : budget_(budget) {
    started_.reserve(entries.size());
    const auto optional_count = std::ranges::count(entries, ComponentRequirement::optional,
                                                   &RuntimeComponentEntry::requirement);
    diagnostics_.optional_failures.reserve(static_cast<std::size_t>(optional_count));
    entries_.swap(entries);
    for (auto& entry : entries_) {
        entry.component->owner_ = this;
    }
}

bool RuntimeComponent::commit_action(bool startup) const {
    if (!owner_) {
        return false;
    }
    std::lock_guard lock{owner_->mutex_};
    return owner_->state_ == (startup ? RuntimeState::starting : RuntimeState::running);
}

ShutdownContext RuntimeComponent::begin_rollback() {
    std::lock_guard lock{owner_->mutex_};
    owner_->begin_shutdown();
    return owner_->shutdown_;
}

Runtime::~Runtime() noexcept {
    if (state_ == RuntimeState::running) {
        (void)request_stop();
    }
    if (state_ == RuntimeState::stopping) {
        (void)finish_stop();
    }
}

Result<StartOutcome> Runtime::start() {
    std::unique_lock lock{mutex_};
    if (driver_active_ || state_ != RuntimeState::created) {
        return std::unexpected{Error{ErrorCode::invalid_state}};
    }
    driver_active_ = true;
    state_ = RuntimeState::starting;
    const auto token = source_.get_token();

    for (std::size_t i = 0; i < entries_.size() && state_ == RuntimeState::starting; ++i) {
        // Admission is committed under the lock. A later request cannot revoke this call.
        const auto& entry = entries_[i];
        lock.unlock();
        auto [result, threw] = invoke_component([&] { return entry.component->start(token); });
        lock.lock();

        if (result) {
            started_.push_back(i);
        } else if (result.error().code() != ErrorCode::cancelled || !token.stop_requested()) {
            if (threw || entry.requirement == ComponentRequirement::essential) {
                begin_shutdown();
                record_failure(std::move(result).error(), i);
            } else {
                diagnostics_.optional_failures.push_back({i, std::move(result).error()});
            }
        }
    }

    if (state_ == RuntimeState::starting) {
        state_ = RuntimeState::running;
        driver_active_ = false;
        return StartOutcome::running;
    }

    if (auto result = cleanup(lock); !result) {
        return std::unexpected{std::move(result).error()};
    }
    return StartOutcome::stopped;
}

void Runtime::begin_shutdown() {
    if (state_ != RuntimeState::stopping) {
        shutdown_.deadline = runtime_detail::deadline_at(runtime_detail::now(), budget_);
        state_ = RuntimeState::stopping;
    }
}

StopRequestOutcome Runtime::request_stop() {
    std::unique_lock lock{mutex_};
    if (state_ == RuntimeState::stopped || state_ == RuntimeState::failed) {
        return StopRequestOutcome::already_terminal;
    }
    if (state_ == RuntimeState::stopping) {
        return StopRequestOutcome::already_requested;
    }

    stop_requested_ = true;
    if (state_ == RuntimeState::created) {
        state_ = RuntimeState::stopped;
        return StopRequestOutcome::accepted;
    }

    begin_shutdown();
    // Publish closure before callbacks can reenter observers. Cleanup waits for dispatch
    // to return so callback captures remain alive while the state mutex is released.
    dispatching_ = true;
    changed_.notify_all();
    lock.unlock();
    source_.request_stop();
    lock.lock();
    dispatching_ = false;
    changed_.notify_all();
    return StopRequestOutcome::accepted;
}

Result<RuntimeSnapshot> Runtime::wait_for_stop_request() {
    std::unique_lock lock{mutex_};
    if (driver_active_ || state_ == RuntimeState::created || state_ == RuntimeState::starting) {
        return std::unexpected{Error{ErrorCode::invalid_state}};
    }

    driver_active_ = true;
    changed_.wait(lock, [this] { return state_ != RuntimeState::running; });
    driver_active_ = false;
    return snapshot_locked();
}

Result<void> Runtime::finish_stop() {
    std::unique_lock lock{mutex_};
    if (driver_active_) {
        return std::unexpected{Error{ErrorCode::invalid_state}};
    }
    if (state_ == RuntimeState::stopped) {
        return {};
    }
    if (state_ == RuntimeState::failed) {
        return copy_failure(*diagnostics_.terminal_error);
    }
    if (state_ != RuntimeState::stopping) {
        return std::unexpected{Error{ErrorCode::invalid_state}};
    }

    driver_active_ = true;
    return cleanup(lock);
}

void Runtime::record_failure(Error error, std::optional<std::size_t> index) {
    if (!diagnostics_.terminal_error) {
        diagnostics_.terminal_error.emplace(std::move(error));
        diagnostics_.terminal_component_index = index;
    }
}

void Runtime::check_deadline() {
    if (runtime_detail::now() >= shutdown_.deadline) {
        record_failure(Error{ErrorCode::timeout}, std::nullopt);
    }
}

Result<void> Runtime::cleanup(std::unique_lock<std::mutex>& lock) {
    changed_.wait(lock, [this] { return !dispatching_; });
    while (!started_.empty()) {
        const auto index = started_.back();
        started_.pop_back();
        check_deadline();
        lock.unlock();
        auto outcome = invoke_component([&] { return entries_[index].component->stop(shutdown_); });
        lock.lock();
        if (!outcome.result) {
            record_failure(std::move(outcome.result).error(), index);
        }
        check_deadline();
    }

    check_deadline();
    driver_active_ = false;
    if (diagnostics_.terminal_error) {
        state_ = RuntimeState::failed;
        return copy_failure(*diagnostics_.terminal_error);
    }
    state_ = RuntimeState::stopped;
    return {};
}

RuntimeSnapshot Runtime::snapshot_locked() const {
    RuntimeSnapshot value{state_, stop_requested_, std::nullopt};
    if (state_ == RuntimeState::failed) {
        value.failure_code = diagnostics_.terminal_error->code();
    }
    return value;
}

RuntimeSnapshot Runtime::snapshot() const {
    std::lock_guard lock{mutex_};
    return snapshot_locked();
}

Result<RuntimeDiagnostics> Runtime::diagnostics() const {
    std::lock_guard lock{mutex_};
    try {
        return diagnostics_;
    } catch (const std::bad_alloc&) {
        return std::unexpected{Error{ErrorCode::resource_exhausted}};
    }
}

} // namespace universal
