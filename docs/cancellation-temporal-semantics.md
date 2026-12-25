# Cancellation and Temporal Semantics

## 1. Scope

Task 044 introduces optional native cooperative cancellation and local
monotonic deadlines, with non-consuming timed completion observation.
No scheduler, implicit worker, global cancellation state or automatic
authority propagation is required. The execution lifecycle, borrowed
context and business outcome contracts remain independent. Include
`ue/execution/Cancellation.hpp`, `ue/execution/Temporal.hpp` and, for
timed completion, `ue/execution/Completion.hpp`.

```mermaid
flowchart LR
    S[Cancellation source] --> T[Standard stop token]
    T --> W[Caller-owned worker]
    W --> A[Explicit acknowledgement]
    D[Monotonic deadline] --> O[Completion observer]
    W --> P[Producer]
    P --> O
    W --> L[Explicit lifecycle record]
```

The arrows represent relationships, not automatic transitions.
A request, acknowledgement, readiness, business outcome, and actual
termination are separate facts.

## Installed cancellation and time declarations

All declarations below are in ue::execution. CancellationSource
(ue/execution/Cancellation.hpp) owns a standard shared stop state, not
a worker. Default construction is noexcept and absent. Move construction
and assignment are noexcept; copying is deleted.

| Public operation | Inputs and outcome |
| --- | --- |
| CancellationSource::Create | Static noexcept TResult<CancellationSource>; allocation failure is not_enough_memory. |
| IsValid | noexcept bool, stop_possible of the owned source. |
| GetToken | noexcept std::stop_token by value. |
| RequestStop | noexcept TResult<bool>; true on first request, false if already requested, InvalidState if absent. |

Standard stop callbacks can execute synchronously inside RequestStop.
Do not move or destroy the source during an active operation.

CancellationAcknowledgement is a separate execution-side record.
Default construction uses an empty token; explicit construction takes
std::stop_token by value. Both constructors are noexcept. Copying,
moving and assignment are deleted. IsStopRequested and IsAcknowledged
are noexcept bool observations. Acknowledge returns noexcept
TResult<bool>: InvalidState before a request, true for the first
acknowledgement, false thereafter. The caller establishes the fact of
handling; any concurrent access involving a write requires external
synchronization. Neither request nor acknowledgement proves termination.

Include ue/execution/Temporal.hpp. MonotonicClock aliases steady_clock;
MonotonicDuration aliases its duration, Deadline its time_point, and
OptionalDeadline is optional<Deadline>.

| Function | Contract |
| --- | --- |
| MakeDeadline | Template constrained to exact Deadline and MonotonicDuration types by value; noexcept TResult<Deadline>. Negative duration is invalid_argument, overflow is value_too_large. |
| IsExpired | Deadline and current Deadline by value; constexpr noexcept bool, true at equality or later. |
| IsExpired | Const OptionalDeadline reference and current Deadline; constexpr noexcept bool, false for absence. |

Perform unit conversion safely before MakeDeadline. The maximum
time point remains a real deadline, not absence. The clock is local
and monotonic, not a wall-clock or portable serialized instant.

## 2. Cancellation ownership and request semantics

CancellationSource owns one standard stop source. Default construction
has no associated state. Create returns TResult of CancellationSource
and maps allocation failure to not_enough_memory. The source is move-only.
GetToken returns a copyable standard stop token. A token can outlive
the source, but an unrequested token without any remaining source is
no longer stop-possible. A requested token remains requested.

| Operation | Contract |
| --- | --- |
| CancellationSource::Create() | Explicit fallible shared-state creation |
| IsValid() | Source has an associated request state |
| GetToken() | Standard stop_token by value |
| RequestStop() | TResult of bool, true for the first request, false for a repeated request |
| RequestStop() on empty source | InvalidState |

The source is not resettable. Moving into an occupied source releases
the previous source without requesting stop. Move assignment explicitly
move-constructs a temporary and swaps states before its destruction.
This preserves the standard ownership contract on implementations where
direct stop_source move assignment fails to release the old source count.
The regression test is retained; no additional shared state is allocated.
RequestStop is non-const, matching the standard source interface.

No implicit stop request is issued by destroying a source or observer.
Standard stop callbacks may execute synchronously and reentrantly
during request or registration. They must not throw. The caller must
not move or destroy a source during an active operation. No stronger
callback latency or lock-order guarantee is provided.

## 3. Explicit acknowledgement

CancellationAcknowledgement retains a selected token by value and a
local monotonic acknowledgement flag. The record is neither copyable
nor movable. IsStopRequested queries the standard token; IsAcknowledged
queries the record. Acknowledge returns InvalidState before a request,
true on first acknowledgement, and false on repetition. The executing
side establishes handling before recording it. External synchronization
is required for concurrent access involving a write to the record.

```mermaid
stateDiagram-v2
    [*] --> NotRequested
    NotRequested --> Requested: RequestStop
    Requested --> Requested: Repeated request
    Requested --> Acknowledged: Explicit Acknowledge
    Acknowledged --> Acknowledged: Repeated acknowledgement
```

Neither request nor acknowledgement proves termination. A request may
arrive after work or effects, or may not be handled at all. No rollback,
forced thread interruption, implicit authority revocation or lifecycle
transition follows from this contract.

## 4. Local monotonic time

MonotonicClock aliases std::chrono::steady_clock. MonotonicDuration
and Deadline are its duration and time_point. OptionalDeadline is an
optional Deadline; absence is distinct from Deadline::max().

MakeDeadline takes exact native Deadline and MonotonicDuration types.
Callers must perform any unit conversion safely before invoking it.
The supplied reference instant makes arithmetic deterministic.
Negative duration returns invalid_argument; zero is permitted.
Addition beyond the representable maximum returns value_too_large.
The check compares the reference with maximum minus nonnegative
duration before adding, avoiding subtraction of an arbitrary reference
from the maximum. IsExpired uses the inclusive boundary now >= deadline;
an absent optional deadline never expires.

No wall-clock conversion, serialization, cross-process comparison or
distributed-clock guarantee is supplied. These are local temporal
references, not automatically enforced execution deadlines.

## 5. Timed completion

Task 043's Wait, IsReady and Consume remain unchanged. The observer
also exposes WaitUntil with an exact Deadline and WaitFor with an
exact MonotonicDuration. Both return TResult of void, without consuming
the state. WaitFor validates the observer, then constructs a checked
deadline from the current monotonic clock and the supplied duration.
Invalid duration is rejected even when the channel is ready.

```mermaid
flowchart TD
    V{Valid observer} -->|No| E[InvalidState]
    V -->|Yes| R{Readiness observed}
    R -->|Yes| S[Success]
    R -->|No| D{Deadline elapsed}
    D -->|Yes| T[timed_out]
    D -->|No| W[Native timed wait]
    W -->|Ready| S
    W -->|Timeout| T
```

WaitUntil first checks readiness, including abandonment, before checking
expiration. Readiness observed before this check succeeds even with a
past deadline. A publication concurrent with the deadline check may
race with expiration; a timeout is not evidence that publication did
not occur at a particular instant. Native future errors retain their
error code. A deferred status is not valid for this promise-backed
channel. Successful wait reports readiness, not a successful business
outcome. Consume still retrieves the payload or broken_promise once.

Neither expiration nor a stop request consumes the observer. A stop
request does not interrupt an existing future wait. No helper thread
or polling loop is introduced to combine these mechanisms. There is
no hard real-time wakeup bound; a timed wait may return later than its
deadline. The caller may explicitly request stop after an expired wait.

```mermaid
sequenceDiagram
    participant C as Caller
    participant W as Worker
    C->>W: Move producer and copy token
    W->>C: Signal entered
    C->>C: WaitFor expires
    C->>C: RequestStop
    C->>W: Release handling gate
    W->>W: Acknowledge handling
    W->>C: Signal acknowledgement
    C->>C: Observe pending completion
    C->>W: Release finish gate
    W->>W: Publish business outcome
    C->>W: Join
    C->>C: Record termination and Consume
```

The SDK consumer demonstrates a nested TResult payload containing an
explicit operation_canceled business outcome. A successful outer
observation does not flatten that inner failure. Worker ownership,
progress, safe points and joining remain caller responsibilities.
Task 042 borrowed context must not escape its valid lifetime.
Tests use latches, including a gate that keeps the worker active after
acknowledgement; no sleep is used as a correctness oracle.

## 6. Performance and allocation evidence

Local x64 size/alignment in bytes: CancellationSource 8/8, stop_token
8/8, CancellationAcknowledgement 16/8, Deadline 8/8, OptionalDeadline
16/8. Shared state storage is excluded from object sizes.

Paired standard and UE measurements use separate translation units,
disabled IPO, 4096 operations per sample and seven timing samples.
Setup and worker creation are outside measurement. The standard
deadline arithmetic uses known representable operands, and token
queries intentionally use the same standard token implementation.

Median nanoseconds per path (standard / UE):

| Phase | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Create | 66.797 / 54.395 | 20.635 / 29.001 | 20.193 / 21.586 |
| Request | 35.278 / 45.068 | 23.543 / 21.393 | 23.327 / 28.685 |
| Query pending | 9.009 / 7.104 | 2.456 / 4.452 | 3.554 / 3.958 |
| Query requested | 10.132 / 7.056 | 3.591 / 3.258 | 4.602 / 4.015 |
| Deadline construction | 3.931 / 2.832 | 3.453 / 4.216 | 3.535 / 3.773 |
| Expiration | 3.662 / 5.249 | 1.841 / 4.254 | 3.472 / 3.318 |
| Absolute expired pending | 85.669 / 159.131 | 6451.499 / 40.338 | 6346.487 / 35.340 |
| Absolute expired ready | 90.430 / 111.987 | 13.760 / 8.703 | 13.026 / 10.359 |
| Relative zero pending | 134.302 / 252.441 | 6.476 / 63.309 | 10.490 / 53.093 |
| Relative zero ready | 93.628 / 142.334 | 12.469 / 35.781 | 9.844 / 43.114 |
| Full lifetime | 130.542 / 136.353 | 76.185 / 73.251 | 67.504 / 86.002 |

All 66 paired allocation observations agreed. Creation and full
lifetime each requested one allocation of 32 bytes on MSVC or 24 bytes
on GCC and Clang, per operation. Full-lifetime deallocations balance
allocations. The remaining measured operations allocated nothing.
The early expiration check avoids the native absolute wait path in the
expired pending case; the observed advantage on Linux is specific to
that workload. These are measurements, not universal guarantees.
No arbitrary timing threshold or positive-wait scheduling benchmark
is used.

## 7. Qualification and limits

A qualified 54 distinct configuration/test pairs after two targeted
repairs, retaining unaffected passing results and requalifying changed
paths. B passed 18 targeted executions across the same six normal
configurations, including six SDK tests. C1 passed three benchmark
configurations, 42 allocation programs, three timing programs and
three allocation-failure tests. C2 passed 132 instrumented native
suite executions (44 per toolchain). MSVC uses ASan; Linux uses
ASan, UBSan and leak detection. The installed SDK consumer remains
excluded from instrumentation under the existing qualification contract.

Integrated local qualification passed 509 CTest executions across six
full and nine optional build configurations, including nine installed
SDK tests. Six empty inventories passed. Five packaging operations
produced eleven archives with successful profile and SDK checks.
Remote qualification and independent archive audit remain separate
integration gates. No TSan claim, general data-race freedom
or universal memory safety follows from this evidence. For stop-aware
condition waits, see [concurrent execution](concurrent-execution.md).
The [waiting channel variants](flow-control.md) accept an explicit
stop token and deadline. This does not add automatic propagation or
stop-aware waits to a completion observer. See the [M04 scenarios](execution-interaction-qualification.md)
for integrated evidence beyond Task 044.

## 8. Approved decisions

| ID | Approved decision |
| --- | --- |
| CT-41-01 | Optional native cancellation and temporal facilities; separate request, acknowledgement, actual termination, outcome, authority and waiting state. No mandatory scheduler, worker, lifecycle coupling, global state, TLS, or implicit propagation. |
| CT-41-02 | Reuse C++23 std::stop_source and std::stop_token for shared cooperative stop state. Explicit fallible source factory; default source has no state, move-only source transfers request ownership, copyable standard tokens may be retained by workers, default token means no associated request. No extra shared state or thread created. Existing native stop tokens interoperate. |
| CT-41-03 | RequestStop reports TResult<bool>: first accepted request true, repeated request false, invalid source InvalidState. A request is monotonic, idempotent and not resettable; source destruction without request does not request stop. Token stop_possible and stop_requested retain standard meanings; no implicit cancellation by observer or source destruction. |
| CT-41-04 | Acknowledgement is an explicit execution-side fact tied to the selected token, separate from checking stop_requested. Proposed noncopyable local record owns a token and a monotonic acknowledgement bit; acknowledge before request or with an unavailable token is InvalidState, first acknowledgement true, repeated false. Record access involving a write requires external synchronization as for ExecutionLifecycle. No implicit transition or claim that work stopped. |
| CT-41-05 | Cancellation is cooperative. Workers check explicit tokens at contract-defined safe points, acknowledge only when handling is established, and publish application-defined outcomes. A request may be ignored or arrive after effects or completion; no forced thread termination, rollback, implicit authority revocation or automatic lifecycle transition. Standard stop callbacks, if callers choose to register them, can execute synchronously/reentrantly on requesting or registering threads and must not throw; no new callback registry or stronger latency guarantee. |
| CT-41-06 | Native local temporal references use std::chrono::steady_clock, its duration and time_point. Explicit optional deadline absence, not a magic maximum timestamp; no UTC/wall-clock conversion, serialization, cross-process clock comparison or distributed guarantee. |
| CT-41-07 | Provide checked construction of a deadline from a nonnegative native duration and explicit reference instant (convenience current-clock overload if useful); zero allowed, negative invalid_argument, unrepresentable addition value_too_large. Avoid unchecked arithmetic and implicit narrowing conversions; deterministic boundary tests use explicit reference instants. Expiration is now >= deadline. |
| CT-41-08 | Extend Task043 observer with non-consuming WaitUntil and, if useful, WaitFor implemented using the same checked construction. TResult<void>: success means shared state ready (including abandonment), timed_out means observation limit expired without observed readiness, InvalidState for invalid observer, native future_error code preserved. Immediate readiness checked before expiry; simultaneous readiness/deadline races follow documented observation semantics, not proof of publication time. Expiry preserves valid observer and later Consume, never requests cancellation or ends execution. Existing Wait/Consume unchanged. |
| CT-41-09 | Temporal constraints are explicit inputs to applicable behaviors, not automatically enforced execution deadlines. No hard real-time wakeup bound; no polling loop or helper thread solely to combine future and stop token. Stop request alone does not interrupt std::future waiting. A cancellable wait on unrelated primitives, timed stop-aware scheduling, parent/child propagation and broader synchronization are deferred until concrete mechanisms (045+). Caller can explicitly request stop after an expired wait. |
| CT-41-10 | Reuse existing TResult/std::error_code, std::errc::timed_out, invalid_argument, value_too_large, not_enough_memory, operation_canceled only when a contract actually establishes cancellation; existing InvalidState for unusable objects. Map creation allocation failure and applicable future errors; no new engine enum. No mandatory result shape for business payloads. |
| CT-41-11 | Qualify deterministic inter-thread scenarios using jthread and latches: pre-request, duplicate request, token lifetime/source moves and absence, acknowledgement, request without acknowledgement/termination, deadline boundary/overflow, expired pending wait, already-ready expired wait, abandonment, successful later consumption, explicit stop after timeout and worker result. No sleep-based correctness oracle, no unsafe borrowed context escape. Positive wait expiry tested without narrow elapsed-time threshold; release gates before joining even on failure. |
| CT-41-12 | English documentation and visual contracts, SDK packaging and explicit consumer example, paired standard baseline measurements of source creation/request/query and temporal/wait operations, allocation/layout checks, separate thread setup. Preserve all17 CI gates, normal/optional builds and sanitizer/archive qualification; no new TSan gate or claim of Q-14 complete qualification alone. A native cancellation and checked temporal contracts; B completion integration and deterministic worker examples; C1–C4 existing qualification workflow. No version advance. |
