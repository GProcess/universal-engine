# Runtime specification

**DD004 integrated through PR #7** · Daemon and supervision planned

[ADR 0002](../decisions/0002-initial-functional-scope.md) selects the first use case and
[ADR 0004](../decisions/0004-runtime-and-supervision.md) records the lifecycle and supervision
decisions. DD004 specifies the in-process lifecycle below.

## First usable release

The [v0.1.0 scope](../releases/v0.1.0.md) starts with a foreground daemon and CLI for the current
OS user. Use the [System Provider](system-provider.md) for on-demand system information.
The runtime owns the temporary logging level change and graceful shutdown request
independently of the provider. A temporary change applies to the running instance.

PR #6 integrated the native C++ implementation. [DD005](registry.md) adds local discovery,
activation and authorized typed operations for trusted hosts. IPC invocation remains planned.

Start with built-in defaults, optional TOML, configurable provider activation, human-readable CLI
output with optional JSON, and console logging. Configure persistent logging in a later release
and introduce persistence when a concrete need exists. Keep defaults and configuration validation
explicit. The [IPC specification](ipc.md) defines the accepted transport and application protocol.
Exact wire types and configuration precedence and validation details remain open.

Add native service integration after the foreground release. Progressively support machine-wide,
per-user, and independent instances. Define the ownership, access, and deployment boundaries of
each instance model as it is introduced.

## Lifecycle and ownership

**DD004** · Task 011 integrated through PR #7

Link a trusted C++23 host to `Universal::Runtime` and include `<universal/runtime.hpp>`.
The library depends on Core and standard threading. It starts no permanent thread, loads no
providers and grants no permissions. The host supplies the components and authorizes their
effects. The daemon and public runtime controls remain future work.

`make_runtime(options, std::move(entries))` takes options and an ordered vector of
`RuntimeComponentEntry` by value. It returns a non-null unique owner on success. Empty is valid.
Null components, unknown requirements, invalid timeouts and optional entries whose component
returns true from `requires_essential()` give `invalid_argument`. Construction
reserves success indices and optional failure slots, with storage bounded by the supplied count.
Failure releases transferred ownership without calling hooks. Allocation or capacity failure
gives `resource_exhausted`, synchronization initialization failure gives `internal_error`.

Each independent instance has one lifecycle. Transfer the unique pointer to transfer ownership.
Create a fresh instance to restart. A pre-start request ends the lifecycle without calling any
component. Otherwise startup either publishes running or drives its own unwind. Both rollback
and normal shutdown publish a terminal state only after reverse cleanup.

```mermaid
stateDiagram-v2
    accTitle: DD004 runtime lifecycle
    accDescr: A created runtime can stop before startup. Interrupted startup and failed startup unwind through stopping. Running also enters stopping on request. Cleanup ends in stopped or failed.
    [*] --> created
    created --> stopped: Stop before start
    created --> starting: Start
    starting --> running: Startup complete
    starting --> stopping: Stop requested during startup
    starting --> stopping: Failure requires rollback
    running --> stopping: Stop accepted
    stopping --> stopped: Cleanup complete without failure
    stopping --> failed: Cleanup complete with a retained cause
    stopped --> [*]
    failed --> [*]
```

### Methods and concurrency

One logical driver owns `start`, `wait_for_stop_request` or `finish_stop` at a time. Overlapping
or recursive driver calls, including a second waiter, return `invalid_state`. The table applies
when the driver is free. Invalid calls leave the lifecycle unchanged.

| State | `start()` | `request_stop()` | `wait_for_stop_request()` | `finish_stop()` |
| --- | --- | --- | --- | --- |
| created | Begin startup | `accepted`, directly stopped | `invalid_state` | `invalid_state` |
| starting | `invalid_state` | `accepted`, enter stopping | `invalid_state` | `invalid_state` |
| running | `invalid_state` | `accepted`, enter stopping | Wait for transition | `invalid_state` |
| stopping | `invalid_state` | `already_requested` | Immediate snapshot | Drive reverse cleanup |
| stopped | `invalid_state` | `already_terminal` | Immediate snapshot | Success without work |
| failed | `invalid_state` | `already_terminal` | Immediate snapshot | Retained failure without work |

Driver handoff between completed calls requires synchronization and respect for component thread
affinity. Waiting keeps driver ownership while a condition variable releases the mutex and checks
the state predicate on wake. The host may instead run its own loop. End all concurrent access
before destruction. The nonthrowing destructor synchronously requests and finishes outstanding
shutdown, reusing any existing deadline. It may block and cannot report errors.

Requests and observations may run concurrently with driver work. The state mutex serializes
each startup admission, publication of running and first stop acceptance. Acceptance closes
admission, records the explicit request and wakes a waiter before synchronous token dispatch.
An admitted call can still succeed and incur cleanup. If shutdown wins during startup, `start`
returns `StartOutcome::stopped` after clean unwind or the first terminal error. If publication
wins, `start` returns `StartOutcome::running` even if shutdown immediately follows. The host
then drives `finish_stop`. No component hook, callback dispatch or destruction runs under the lock.

`snapshot()` returns a coherent value without allocation. Only failed carries a `failure_code`.
Failure-driven rollback alone leaves `stop_requested` false, even if a request arrives during
rollback. `diagnostics()` copies the first terminal error known so far, its original component
index when known, and ordered optional startup failures. It can show a cause during stopping.
Each observation describes one instant and confers no lease on later state. Diagnostic copies
outlive the instance. Restrict disclosure under the [Core rules](core-contracts.md#disclosure-and-diagnostics).
If copying fails for lack of memory, retry after `resource_exhausted`. A lifecycle error return
can fall back to its original code and native cause while retaining all diagnostic text internally.

### Component obligations and failure order

- Startup follows entry order. Each success earns exactly one stop in reverse order. A failed
  start must undo its own partial acquisitions. A returned optional failure records the complete
  error at its zero-based index and leaves a gap in cleanup. Essential is the default.
- Each instance supplies its own stop token. Reserve `cancelled` for actual cooperation with that
  token. Without a requested token the error follows ordinary failure rules. A real essential
  failure takes priority over a racing request and expiry first observed on that return.
- Scope callback registrations to component startup. Keep targets alive until deregistration
  completes. Callbacks can execute inline on the requester or during late registration. They
  must be short, nonblocking and nonthrowing. Never wait for the driver, reenter it or clean up
  in a callback. Requests can contend and run callbacks but do not await cleanup. Cleanup waits
  for in-flight dispatch to finish.
- Stop must leave the component quiescent and safe to destroy even on failure. Preserve external
  resources unless the contract explicitly specifies otherwise. Continue through
  all successful starts, including optional components. Keep the first terminal cause unchanged.
  Trusted hooks may throw only with the same rollback or quiescence guarantee as a returned
  failure. Throws trigger failed shutdown even for optional components. Translate `std::bad_alloc`
  to `resource_exhausted` and other exceptions to `internal_error`, omitting exception text.
  Components must terminate if integrity is compromised or uncertain. Destructors must never throw.

### Shutdown budget

`RuntimeOptions::shutdown_timeout` defaults to 5,000 ms. Supply positive whole milliseconds
exactly representable in `steady_clock::duration`. At first acceptance or failure rollback,
whichever comes first, the runtime computes one absolute deadline, saturating at the maximum
time point if addition would overflow. Every stop receives it in `ShutdownContext`. Repeated
requests never extend it. Host delay, cancellation and cleanup all consume the budget.

Reaching the deadline counts as expiry. The driver checks before and after each stop and at
completion, even for an empty composition. A stop error wins over expiry first observed on
that return. Previously observed expiry retains `timeout` unless an earlier failure already
won. Cleanup continues with the same deadline. A noncooperative component can delay the caller
indefinitely. There is no forced interruption, watchdog or hard return guarantee.

### Host examples

Both functions take a newly created runtime by reference. The embedded host chooses when
to stop. The waiting host relies on a separate caller to request stop and must coordinate
that caller's lifetime before destroying the runtime.

**Compilable example** · See the [host guide](../guides/host.md) for build context and tests.

```cpp
#include <universal/runtime.hpp>

#include <expected>
#include <utility>

universal::Result<void> embedded(universal::Runtime& runtime) {
    auto started = runtime.start();
    if (!started) {
        return std::unexpected{std::move(started).error()};
    }
    if (*started == universal::StartOutcome::running) {
        // Run the host's own event loop here.
        (void)runtime.request_stop();
    }
    return runtime.finish_stop();
}

universal::Result<void> waiting(universal::Runtime& runtime) {
    auto started = runtime.start();
    if (!started) {
        return std::unexpected{std::move(started).error()};
    }
    if (*started == universal::StartOutcome::running) {
        auto wake = runtime.wait_for_stop_request();
        if (!wake) {
            return std::unexpected{std::move(wake).error()};
        }
    }
    return runtime.finish_stop();
}
```

## Provider activation

**DD005 integrated through PR #8.** See [registry admission](registry.md#admission-and-shutdown).
Runtime binds each owned component during construction. A component can commit one action
with `commit_action()` under the same mutex used for stop acceptance. Use the startup form only
inside its admitted start. A failing essential start can call `begin_rollback()` before local
cleanup to close admission and obtain the shared deadline. The component must return the failure.
Startup callbacks still expire with start. Components can also use the token during running
work if each registration ends with its call and shutdown drains these users.

Support eager, lazy, and disabled policies. Activate eager providers during startup and lazy
providers when an authorized operation first needs them. Availability reporting may describe a
disabled or failed provider without activating it. Initially the runtime retains activated
providers until shutdown. Contain recoverable provider failures and report the affected
capabilities as unavailable where appropriate.

**Activation and ownership.** Policy controls when an instance initializes. A successful
activation transfers ownership to the runtime for the rest of the instance lifecycle. An essential
startup failure follows the engine startup failure path. Optional failures leave the provider
unavailable.

```mermaid
flowchart LR
    accTitle: Target provider activation and ownership
    accDescr: Eager providers initialize during startup, lazy providers on first authorized use, and disabled providers stay unavailable.
    policy{"Activation policy"}
    startup["During startup"]
    demand["First authorized use"]
    activate{"Initialize provider"}
    unavailable["Unavailable"]
    failed["Fail engine startup"]
    owned["Runtime retains activated provider"]
    release["Release at engine shutdown"]
    policy -->|Eager| startup
    policy -->|Lazy| demand
    policy -->|Disabled| unavailable
    startup --> activate
    demand --> activate
    activate -->|Success| owned
    activate -->|Recoverable activation failure| unavailable
    activate -->|Essential startup failure| failed
    owned --> release
```

## Execution and shutdown guarantees

Shutdown must reject new work, drain or cooperatively cancel admitted work within the
documented limits and release owned resources. Preserve external resources unless the
operation explicitly requires otherwise. See [component obligations](#component-obligations-and-failure-order)
and [registry admission](registry.md#admission-and-shutdown) for current in-process behavior.

For future IPC, [acknowledge acceptance](ipc.md#sessions-and-outcomes) before closing the
connection when possible. Completion is a separate lifecycle outcome.

Begin with synchronous typed native contracts. Introduce a mix of synchronous and asynchronous
execution progressively, at boundaries that need it. Document thread safety for every contract.
Add long-running task handles and typed events as concrete use cases emerge.

Define cooperative cancellation and document its guarantees for each operation. Use explicit
deadlines and monotonic clocks for elapsed time. Some blocking native calls cannot be interrupted.
Bound queues and define overload behavior so status and shutdown remain responsive. Distinguish
cancellation from timeout in results. The registry sets in-process limits. Transport budgets remain open.

Contain recoverable provider failures within a defined boundary. Terminate when engine process
integrity is compromised. Recovery after termination belongs to the assigned supervisor.

## Supervision and recovery

The initial foreground daemon has no automatic restart. Prefer native operating system supervision
for the engine itself in managed deployments. An optional project-specific supervisor may be
considered later if a real deployment justifies it. The engine may supervise workloads it manages.
Assign one restart authority to each process at a time.

**Target supervision boundaries.** In a later managed deployment, one selected authority
supervises the engine. A separate authority assignment applies to each workload. The engine can
take that role for workloads it manages.

```mermaid
flowchart LR
    accTitle: Target process supervision boundaries
    accDescr: The foreground engine has no automatic restart. Later deployments prefer native OS supervision and may use a project-specific supervisor if justified. Each process has one restart authority.
    foreground["Initial foreground engine without automatic restart"]
    subgraph managed ["Later managed deployment"]
        native["Native OS supervision"]
        optional["Optional project-specific supervisor"]
        authority{"Select one engine restart authority"}
        engine["Engine process"]
        workload["Managed workload"]
        native -->|Preferred| authority
        optional -->|If justified| authority
        authority --> engine
        engine -->|When assigned authority| workload
    end
```

Restart after failure only under explicit policy. Prevent crash loops with bounded attempts,
backoff where supported, and diagnostics. Stop retrying permanent failures. Add configurable
recovery policies for isolated providers, health checks, and watchdogs as needed. Use existing
service managers and native mechanisms where appropriate.

See the [open design questions](overview.md#open-design-questions) for execution, benchmarking,
and deployment details that require further design.
