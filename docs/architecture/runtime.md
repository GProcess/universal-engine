# Runtime specification

**Accepted design requirements** · Implementation planned

[ADR 0002](../decisions/0002-initial-functional-scope.md) selects the first use case and
[ADR 0004](../decisions/0004-runtime-and-supervision.md) records the lifecycle and supervision
decisions. The diagrams describe intended behavior.

## First usable release

The [v0.1.0 scope](../releases/v0.1.0.md) starts with a foreground daemon and CLI for the current OS user. Use the
[System Provider](system-provider.md) for on-demand system
information. The runtime owns the temporary logging level change and graceful shutdown request
independently of the provider. A temporary change applies to the running instance.

Task 010 provides the native C++ implementation. Runtime activation, registry and discovery,
authorization, and IPC invocation remain planned integration work.

Start with built-in defaults, optional TOML, configurable provider activation, human-readable CLI
output with optional JSON, and console logging. Configure persistent logging in a later release
and introduce persistence when a concrete need exists. Keep defaults and configuration validation
explicit. The [IPC specification](ipc.md) defines the accepted transport and application protocol.
Exact wire types and configuration precedence and validation details remain open.

Add native service integration after the foreground release. Progressively support machine-wide,
per-user, and independent instances. Define the ownership, access, and deployment boundaries of
each instance model as it is introduced.

## Lifecycle and ownership

Use RAII and explicit ownership. Prefer unique ownership where practical and initialize components
in dependency order. Fail startup if an essential component fails. Keep the instance usable when
an optional component fails and report it as unavailable where disclosure is permitted.

**Target engine lifecycle.** A normal instance starts, runs, stops, and finishes stopped.
Essential startup failures or fatal engine failures lead to the failed outcome. Fatal loss of
process integrity can terminate the process before it can record a transition or clean up.

```mermaid
stateDiagram-v2
    accTitle: Target engine lifecycle
    accDescr: Normal startup leads to running and graceful shutdown to stopped. Essential startup or fatal engine failure leads to failed.
    [*] --> starting
    starting --> running: Essential components ready
    starting --> failed: Essential startup failure
    running --> stopping: Shutdown requested
    stopping --> stopped: Shutdown completes
    running --> failed: Fatal engine failure
    stopping --> failed: Fatal engine failure
    stopped --> [*]
    failed --> [*]
```

Make shutdown requests idempotent and coordinate state transitions safely under concurrency.
Reject new work once graceful shutdown begins. Drain or cancel work within documented limits,
then release owned resources. Preserve external resources unless the applicable contract explicitly
requires otherwise. Document shutdown behavior when work cannot finish or cooperate by its deadline.
For local IPC, [acknowledge acceptance](ipc.md#sessions-and-outcomes) before closing the connection
when possible. Completion is a separate lifecycle outcome.

## Provider activation

Support eager, lazy, and disabled policies. Activate eager providers during startup and lazy
providers when an authorized operation first needs them. Availability reporting may describe a
disabled or failed provider without activating it. Initially the runtime retains activated
providers until shutdown. Contain recoverable provider failures and report the affected
capabilities as unavailable where appropriate.

**Target activation and ownership.** Policy controls when an instance initializes. A successful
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

Begin with synchronous typed native contracts. Introduce a mix of synchronous and asynchronous
execution progressively, at boundaries that need it. Document thread safety for every contract.
Add long-running task handles and typed events as concrete use cases emerge.

Define cooperative cancellation and document its guarantees for each operation. Use explicit
deadlines and monotonic clocks for elapsed time. Some blocking native calls cannot be interrupted.
Bound queues and define overload behavior so status and shutdown remain responsive. Distinguish
cancellation from timeout in results. Concurrency mechanisms and numeric limits remain open.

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
