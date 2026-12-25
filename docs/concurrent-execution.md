# Concurrent Execution

## 1. Scope

Task 045 introduces two optional native facilities:
`ue/execution/ExecutionWorker.hpp` and `ue/execution/ConditionWait.hpp`.
They compose with [Execution Lifecycle](execution-lifecycle.md),
[Execution Context](execution-context.md),
[Asynchronous Completion](asynchronous-completion.md), and
[Cancellation and Temporal Semantics](cancellation-temporal-semantics.md).
Direct standard facilities and specialized execution environments remain
valid. No scheduler, worker pool, dispatcher, global state, coroutine
runtime or mandatory thread dependency is introduced in ue::core.

```mermaid
flowchart TD
    C["Consumer"]
    D["Direct call"]
    W["Optional ExecutionWorker"]
    S["Specialized execution environment"]
    C --> D
    C --> W
    C --> S
    W --> T["Native jthread"]
    W --> K["Standard stop token"]
    T --> P["Explicit completion producer"]
    T --> L["Externally synchronized lifecycle"]
```

## Installed concurrency declarations

Include ue/execution/ExecutionWorker.hpp. CExecutionCallable requires
a complete decayed callable, nothrow construction from the supplied
argument, nothrow move construction and destruction, and noexcept
invocation of its lvalue with a moved std::stop_token returning void.

ExecutionWorker is default constructible noexcept and nonjoinable,
move constructible noexcept, neither copyable nor assignable.

| Public operation | Inputs and outcome |
| --- | --- |
| Start | Static constrained template accepting forwarding reference; noexcept TResult<ExecutionWorker>. Launches owned jthread; system_error code or not_enough_memory on failure. |
| IsJoinable | noexcept bool, native joinability. |
| GetToken | noexcept std::stop_token, empty when nonjoinable. |
| RequestStop | noexcept TResult<bool>; InvalidState when nonjoinable, otherwise first-request indication. |
| Join | noexcept TResult<void>; InvalidState when nonjoinable, preserves system_error code. Success observes native termination and establishes visibility. |

The callable can start before Start returns. Launch failure does not
restore a moved callable. Join does not request stop. Destruction of a
joinable owner requests stop and joins, potentially indefinitely.
Do not concurrently mutate or destroy the owner, or destroy it from
its own worker. Native termination is distinct from a business result.

Include ue/execution/ConditionWait.hpp. CConditionPredicate requires
std::invoke of a predicate lvalue to be noexcept and return bool.
WaitForCondition takes condition_variable_any&, unique_lock<mutex>&,
stop_token by value, const OptionalDeadline& and constrained predicate
forwarding reference, returning TResult<void> (not noexcept).

The calling thread must own the lock; all predicate state uses the
same mutex. The predicate must not block, relock or invalidate state.
An absent or unowned lock returns InvalidState. A satisfied predicate
takes precedence over stop and expiry; otherwise stop is
operation_canceled, expiry is timed_out. A successful wait observes
readiness under the lock without consuming an item. System errors
and bad_alloc are mapped to their codes and not_enough_memory.
Caller owns the condition, lock and predicate state throughout.

## 2. Native worker ownership

ExecutionWorker owns at most one standard jthread. Empty construction
creates no thread. Move construction transfers the sole owner.
Copy construction, copy assignment and move assignment are deleted;
implicit replacement could otherwise request stop and block.

| Operation | Contract |
| --- | --- |
| Start(callable) | Explicit fallible creation; TResult of ExecutionWorker |
| IsJoinable() | Native joinability, not a business lifecycle state |
| GetToken() | Standard stop_token by value for a joinable owner; empty token otherwise |
| RequestStop() | TResult of bool; first request true, repeated request false |
| Join() | TResult of void; waits for actual native termination without requesting stop |
| Destructor | Standard jthread cooperative request followed by join when joinable |

The callable is explicitly decay-owned and invoked as an lvalue with a
standard stop token. Construction from the selected argument, movement,
destruction and invocation must be nonthrowing. The return type is
exactly void. Move-only closures are supported; lvalue move-only
callables must be explicitly moved. The worker may start before Start
returns. Failed launch does not restore a moved callable. Applicable
system_error codes are preserved; bad_alloc maps to not_enough_memory.
Do not infer that every native resource exhaustion is reproducibly
injectable or reported as bad_alloc.

```mermaid
stateDiagram-v2
    [*] --> Empty
    Empty --> Joinable: Successful Start (new owner)
    Joinable --> Joinable: RequestStop
    Joinable --> Joined: Successful Join
    Joinable --> [*]: Destructor requests stop and joins
    Joined --> [*]
    Empty --> [*]
```

Joinability can persist after the callable has returned, until join.
The owner is invalid for stop or join when empty, moved-from or joined.
Previously copied tokens retain the standard stop-state lifetime even
after join; the joined owner does not expose a new token. Stop requests
do not establish acknowledgement or termination. Join does not request
stop. Successful join synchronizes with native thread completion.
The owner must remain outside its own worker, and not be concurrently
mutated or destroyed. No detach, implicit cancellation of other
workers, forced termination or bounded join/destruction is supplied.
The callable must cooperate for practical cleanup; a nonreturning
callable may block the owner indefinitely.

## 3. Stop-aware condition observation

WaitForCondition accepts a caller-owned condition_variable_any,
unique_lock of mutex, explicit stop_token, OptionalDeadline and an
exact bool nonthrowing predicate invoked as an lvalue. A default token
has no stop state; an absent deadline means no time bound. Relative
deadlines can be constructed using MakeDeadline.

The calling thread must own the supplied mutex, and the condition,
mutex and referenced state must remain valid during the entire use.
All accesses to the predicate state use the same synchronization.
The helper rejects a missing association or a lock that does not
report ownership; it cannot detect ownership by the wrong thread.
The predicate must not block, recursively lock or invalidate state.
The helper never copies or stores the predicate beyond the call.
It uses native stop-aware predicate waits without a polling loop,
helper thread, engine-owned state or callback registry.

```mermaid
flowchart TD
    A["Check lock association and ownership"]
    B{"Predicate satisfied?"}
    C{"Stop requested?"}
    D{"Deadline expired?"}
    E["Native stop-aware predicate wait"]
    F{"Satisfied under lock?"}
    G{"Stop observed?"}
    S["Success"]
    X["operation_canceled"]
    T["timed_out"]
    A --> B
    B -->|Yes| S
    B -->|No| C
    C -->|Yes| X
    C -->|No| D
    D -->|Yes| T
    D -->|No| E
    E --> F
    F -->|Yes| S
    F -->|No| G
    G -->|Yes| X
    G -->|No, timed wait| T
```

The result is a non-consuming TResult of void. Success means the
predicate was observed true while holding the lock. Otherwise, an
observed stop takes precedence over expiration. A timeout does not
prove the predicate was false at every earlier instant. Races are
resolved by observation, not by reconstructing event timestamps.
Notification without readiness does not finish the wait. The native
wait reacquires the lock before normal return. If native lock
reacquisition fails, the standard may terminate rather than return
an error. Applicable system_error and bad_alloc are mapped; invalid
lock association or ownership is InvalidState. No hard wakeup,
lock-reacquisition or callback-completion bound is promised.

## 4. Composition and authority

```mermaid
sequenceDiagram
    participant O as Owner
    participant W as Worker
    participant C as Completion observer
    O->>W: Move callable and producer
    W->>W: Explicit lifecycle start
    O->>W: RequestStop
    W->>W: Observe stop, acknowledge
    W->>C: Publish business outcome
    W-->>O: Actual native completion
    O->>O: Join, record termination
```

The order illustrated is one cooperative scenario, not an automatic
transition sequence. Completion readiness (including abandonment),
business outcome, request, acknowledgement, actual termination and
effects remain separate. Use explicit ownership, copied tokens and
external synchronization of shared records. A successful Join allows
the responsible owner to record actual termination; it does not
record it automatically. Mutex release/acquire and native join
establish appropriate visibility. Moving a closure does not extend
borrowed lifetimes.

No implicit execution-context or authority inheritance, delegation,
revocation or access escalation occurs. Protected effects must still
pass the existing effective authority checks. Avoid unknown callbacks
under engine-owned locks; the caller-provided predicate is a narrowly
scoped exception under its own mutex. Stop callbacks can be synchronous
and reentrant. No isolation of untrusted native code, fairness,
lock-free progress, priority, affinity, real-time scheduling,
cross-process execution or automatic thread pool is guaranteed.
One explicit worker consumes one native thread and may fail to start.

## 5. Qualification and measurements

The native suite covers compile-time ownership and callable constraints,
empty/moved/joined states, explicit and destructor stop/join,
native token interoperability, publication visibility, invalid locks,
ready/stop/expiration precedence, positive expiry, false notifications,
wait reuse and integrated completion/lifecycle observation. Latches
and mutex-protected predicates establish deterministic relationships;
no arbitrary sleep duration is a correctness oracle. The installed SDK
consumer demonstrates the optional native mechanism and links
Threads::Threads privately.

The concurrent benchmark pair uses separate operation and timing
translation units with IPO disabled. Standard jthread and stop-aware
condition waits provide reference paths. Start, join, first stop
request and full lifetime use 32 independent states per batch.
Ready, pre-canceled and expired waits repeat on prepared state
4096 times per batch. Setup and cleanup outside the selected operation
are not timed. Each timing path has seven samples, validated per-path
outcomes and checksums; no arbitrary performance threshold. The
allocation executable validates its positive control and reports
caller-thread allocations and requested bytes independently. It
asserts no tracked allocations for the native immediate wait paths.
Tracking is thread-local; do not infer cross-thread allocation balance,
thread-stack size, native OS allocations or total process memory.
Shared runner measurements are observations, not controlled latency
guarantees. OS resource exhaustion and lock-reacquisition failure are
not forcibly injected. Sanitizers do not prove general data-race
freedom; no new mandatory TSan gate or claim of complete Q-14.

```sh
cmake --build build/benchmarks --target ue_run_concurrent_execution_benchmarks
cmake --build build/benchmarks --target ue_run_concurrent_execution_allocation_benchmarks
```

## 6. Approved decisions and limits

The [Round 42 decision record](https://github.com/GProcess/universal-engine/blob/main/development/decisions/045-concurrent-execution.md)
contains CE-42-01 through CE-42-12. This native hosted implementation
does not impose threads on the universal semantic model. Bare-metal,
specialized executors and additional execution mechanisms remain
independent future or domain-specific integrations. No product
version advance follows from Task 045 alone.
