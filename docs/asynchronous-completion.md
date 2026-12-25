# Asynchronous Completion

## 1. Scope

Task 043 provides an optional native one-shot completion channel. It
does not execute work, schedule tasks, create a worker, issue authority,
or change an execution lifecycle record. Synchronous native calls remain
independent. Include `ue/execution/Completion.hpp`.

```mermaid
flowchart LR
    W[Caller-owned worker] --> P[Producer]
    P --> S[Standard shared state]
    S --> O[Consuming observer]
    O --> R[Typed observation result]
```

## Installed completion declarations

Include ue/execution/Completion.hpp. CCompletionPayload permits void,
or a complete cv-unqualified non-array object, excluding in_place_t,
unexpect_t and unexpected specializations, with nothrow move
construction and destruction. The channel does not schedule work.

TCompletionChannel<T> is an aggregate of Producer
(TCompletionProducer<T>) and Observer (TCompletionObserver<T>).
Its static Create returns TResult<TCompletionChannel<T>>; shared
state allocation can fail with not_enough_memory, and future_error
codes are preserved. Endpoints are absent by default, noncopyable,
noexcept movable and move assignable.

| Producer operation | Inputs and outcome |
| --- | --- |
| IsValid | noexcept bool, promise present. |
| Publish | T&& of the exact non-void payload type, or no arguments for void; TResult<void>. Successful publication consumes the producer. |

| Observer operation | Inputs and outcome |
| --- | --- |
| IsValid | noexcept bool, future valid. |
| IsReady | TResult<bool>, non-consuming readiness observation. |
| Wait | TResult<void>, unbounded non-consuming wait. |
| WaitUntil | Exact Deadline by value; TResult<void>, checks readiness before expiry. |
| WaitFor | Exact MonotonicDuration by value; TResult<void>, derives checked absolute deadline. |
| Consume | TResult<T>, waits if needed and consumes future state. For void, successful result has no payload. |

Except for presence observers, these methods are not declared
noexcept. Invalid endpoints report InvalidState; waiting may report
timed_out and future errors preserve the standard error code. Destroying
or replacing an unpublished producer can make the observer ready with
broken_promise; readiness is not success. Consume retains a nested
business result as a payload rather than flattening it. Distinct
endpoints can be used on separate threads; calls on the same endpoint
must not overlap. No implicit cancellation, join or execution outcome.

## 2. Ownership and representation

`ue::execution::TCompletionChannel<T>::Create()` returns a TResult of
the channel. Creation can allocate and is explicit. The channel contains
a sole TCompletionProducer and a sole TCompletionObserver. The endpoints
are movable, not copyable. Default-constructed endpoints are invalid.
Moving an endpoint invalidates its source; moving into an occupied
producer abandons its previous unfulfilled state. There is no reuse or
fanout. The shared state is implemented with std::promise and std::future.
An optional promise permits an invalid producer without a shared state.

The CCompletionPayload concept accepts void or complete, unqualified,
non-array object types with nonthrowing move construction and destruction,
excluding the special types forbidden by std::expected (in_place_t,
unexpect_t and unexpected specializations). References are excluded.
The channel owns the payload object, not resources indirectly borrowed by
that object. The caller must establish appropriate lifetime and external
synchronization for any borrowed content. Task 042's borrowed execution
context must not be retained beyond its valid lifetime.

| Interface | Responsibility |
| --- | --- |
| Create() | Create paired endpoints or return an error |
| Producer.IsValid() | Identify an unfulfilled usable endpoint |
| Producer.Publish(T&&) | Transfer the exact payload once |
| Producer.Publish() | Publish void completion |
| Observer.IsValid() | Identify a state not yet consumed |
| Observer.IsReady() | Return TResult of bool without consuming |
| Observer.Wait() | Wait indefinitely for readiness |
| Observer.WaitUntil(deadline) | Non-consuming timed observation (Task 044) |
| Observer.WaitFor(duration) | Non-consuming relative timed observation (Task 044) |
| Observer.Consume() | Wait if needed, retrieve TResult of T once |

## 3. Completion and outcome

```mermaid
stateDiagram-v2
    [*] --> Pending
    Pending --> Published: Publish
    Pending --> Abandoned: Producer destroyed
    Published --> Consumed: Consume
    Abandoned --> Consumed: Consume error
```

Successful publication invalidates the producer. Invalid or repeated
operations return existing InvalidState, before moving the caller's
payload on invalid publication. Readiness is distinct from validity and
success. Wait and IsReady do not consume the state. An unfulfilled
producer's destruction makes the state ready with broken_promise.
Consume invalidates the observer even when it reports abandonment.

Future errors retain the native std::error_code. The factory maps
std::bad_alloc to not_enough_memory. Payload restrictions avoid throwing
move construction and destruction. The API does not claim a universal
noexcept guarantee. There is no new error enum. Business errors remain
payloads, not transport failures.

```mermaid
flowchart TD
    C[Consume] --> T{Observation succeeded}
    T -->|No| E[Transport error]
    T -->|Yes| V[Owned payload]
    V --> B[Optional application-defined business outcome]
```

A payload of TResult of U yields nested results without flattening.
A successful void completion does not prove a business action succeeded.
Abandonment does not establish cancellation, rollback, actual worker
termination or absence of effects. Dropping the observer does not cancel
the producer or stop the worker.

## 4. Explicit asynchronous use

Distinct producer and observer endpoints may be operated on by different
threads, using standard shared-state synchronization. Access to the same
endpoint must not overlap. No generic synchronization of borrowed
resources, authority grants or lifecycle records is supplied.

```cpp
#include <ue/execution/Completion.hpp>
#include <thread>
#include <utility>

// Inside a function:
auto channel = ue::execution::TCompletionChannel<int>::Create();
if (!channel)
{
    return;
}
std::jthread worker{
    [producer = std::move(channel->Producer)]() mutable
    {
        const auto published = producer.Publish(42);
        // Handle publication failure as appropriate.
        static_cast<void>(published);
    }};
const auto received = channel->Observer.Consume();
worker.join();
// Handle received separately from the worker's business outcome.
```

The caller owns the worker and guarantees progress before invoking a
blocking operation. Task 043 originally introduced no timeout or cancellation
API. Task 044 adds timed observation and independent cooperative cancellation;
see [Cancellation and Temporal Semantics](cancellation-temporal-semantics.md).
The installed SDK consumer links Threads::Threads privately for its
explicit worker demonstration. The completion header does not create
threads or imply a mandatory asynchronous runtime.

```mermaid
sequenceDiagram
    participant M as Caller
    participant W as Worker
    M->>W: Move producer
    W->>M: Signal entered
    M->>M: IsReady returns false
    M->>W: Release latch
    W->>W: Publish owned payload
    M->>M: Wait and Consume
    M->>W: Join
```

Tests use latches rather than sleeps to establish ordering. Worker
abandonment destroys the moved producer inside the worker body.
Tests exercise immediate and deferred success, ownership transfer,
void completion, nested errors, invalid endpoints, repeated operations,
and observer destruction without cancellation.

## 5. Performance evidence

Local x64 producer and observer size/alignment: 32/8 and 16/8 bytes.
Shared state and payload storage are excluded. Paired standard and UE
benchmarks use separate translation units, disabled IPO, 4096 operations
per sample and seven timing samples. Setup is outside phase timing;
worker creation is excluded. These measurements are not scheduling
latency, throughput guarantees or timing thresholds.

Median nanoseconds per path (standard / UE):

| Phase | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Create | 89.404 / 112.280 | 27.114 / 32.748 | 28.148 / 35.842 |
| Publish | 30.249 / 33.716 | 126.050 / 123.564 | 125.107 / 124.726 |
| Pending | 75.024 / 77.808 | 1.758 / 2.100 | 3.943 / 4.177 |
| Ready | 38.647 / 45.264 | 1.884 / 2.579 | 2.986 / 3.135 |
| Consume | 113.892 / 66.113 | 29.590 / 28.574 | 31.417 / 32.366 |
| Full | 102.710 / 108.643 | 147.415 / 146.671 | 161.403 / 166.843 |

All paired allocation observations agree. Creation and full path
requested 208 bytes with one allocation on MSVC, 72 bytes with two
allocations on GCC and Clang, per operation. Publication and readiness
queries allocated nothing in these workloads. Consumption allocated
nothing and freed the shared state. Full-path allocation/deallocation
counts balance. These counts depend on the standard library and are
not a portable guarantee. No additional optimization is justified by
the observed samples alone.

## 6. Qualification and limits

A and B each passed 48 targeted CTest executions across six normal
configurations, including six installed SDK tests each. C1 passed
three benchmark configurations, 39 allocation programs, three
completion timing programs and three allocation-failure tests.
C2 passed 129 instrumented native suite executions (43 per toolchain).
MSVC uses ASan; Linux uses ASan, UBSan and leak detection. The installed
SDK consumer remains excluded from instrumentation under the existing
qualification contract. Normal SDK checks remain mandatory.

Integrated local qualification passed 500 CTest executions across six
full and nine optional build configurations, including nine installed
SDK tests. Six empty inventories passed. Five packaging operations
produced eleven archives with successful profile and SDK checks.
Remote qualification and independent archive audit remain separate
integration gates. No TSan claim, general data-race freedom
or universal memory safety follows from this evidence. Task 044 establishes
[temporal semantics](cancellation-temporal-semantics.md); Task 045 covers broader
concurrency separately.
Q-13, Q-14 and Q-15 are not qualified by Task 043 alone.

## 7. Approved decisions

| ID | Approved decision |
| --- | --- |
| AC-40-01 | Optional native one-shot completion channel; typed producer/observer endpoints, no mandatory lifecycle coupling, executor, scheduler, registry, coroutine runtime or global state. |
| AC-40-02 | Use standard C++23 std::promise<T>/std::future<T> shared state rather than a new synchronization primitive. Explicit factory creation can allocate; no allocation on ordinary direct native calls. Measure costs rather than guarantee zero allocation. |
| AC-40-03 | Single producer and single consuming observer, move-only endpoints. Move transfers ownership; moved-from and consumed endpoints are invalid. No implicit copy, reset, multi-consumer fanout or reuse. |
| AC-40-04 | Typed owning payload T (non-reference, nonthrowing move construction/destruction initially); explicit void completion support. Preserve application-defined outcomes, including TResult<U> as payload; do not make all outcomes conform to a mandatory result type. Nonowning handles inside payload remain caller responsibility. |
| AC-40-05 | Separate completion transport/observation errors from business outcomes. Observe returns TResult<T>, which may contain a business TResult<U>; no flattening. Explicit void success is not a business-outcome guarantee. |
| AC-40-06 | Publish once, immediately or later, from the sole producer. Repeated publish, invalid endpoints and repeated consumption return existing InvalidState; reject before moving from caller payload where practical. No callback or business execution in publication. |
| AC-40-07 | Observer can query readiness without consuming, wait indefinitely, or consume exactly once; readiness also covers abandoned producer. No deferred std::async execution, timeout/deadline/cancel APIs yet (044). A blocking operation must be called only where progress is possible. |
| AC-40-08 | Unfulfilled producer destruction exposes broken_promise through existing std::error_code result; not cancellation, proof of actual termination, rollback or absence of effects. Observer destruction does not stop work. Standard state lifetime is independent of endpoint lifetime. |
| AC-40-09 | Support one producer and one observer operating on distinct endpoints across threads under standard shared-state synchronization. No concurrent access to same endpoint, no generic synchronization of borrowed resources or execution lifecycle. Task045 covers broader concurrency. |
| AC-40-10 | Representative explicit worker ownership with std::jthread and deterministic latch/barrier handoff, immediate and deferred publication, typed outcomes including failure, abandonment/move/invalid cases, no sleeps as correctness oracle. Never retain Task042 borrowed context beyond valid lifetime; no implicit authority transfer. |
| AC-40-11 | Existing result/error conventions; map standard future_error to its native error_code, allocation failure to not_enough_memory where applicable; no new error enum unless justified and approved. Document exceptions at boundaries, constrain payload operations; no universal noexcept guarantee for arbitrary T. |
| AC-40-12 | English API docs, SDK/install package, paired standard-baseline benchmarks (creation, publication, observation, allocation; separate worker setup), sanitizer and all17 CI gates, optional builds and archive audits. No TSan expansion until a concrete applicable plan, no standalone qualification of Q-13/14/15. A core endpoints, B deterministic integration demonstrations, C1–C4 final qualification. No version advance. |
