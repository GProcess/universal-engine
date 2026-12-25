# Flow Control and Failure Semantics

## 1. Optional mechanisms

Task 049 adds `ue/execution/FlowControl.hpp` with
TWaitingMessageChannel, TWaitingEventSource and WaitingByteStream.
They own their direct mechanism privately and add a condition variable.
Direct TMessageChannel, TEventSource and ByteStream contracts, public
types and storage remain unchanged; their private locked operations
are reused. No condition variable, scheduler or worker is added to
direct objects. Waiting owners have additional allocation and storage
costs; native condition implementation costs may vary.

| Variant | Immediate operations | Waiting operations |
| --- | --- | --- |
| TWaitingMessageChannel | TrySend, TryReceive | Send, Receive |
| TWaitingEventSource | Subscribe, Unsubscribe, TryPublish, TryReceive | Publish, Receive |
| WaitingByteStream | TryWrite, TryRead | Write, Read, WriteAll, ReadAll |

Create returns a fallible unique owner. Invalid creation parameters
retain the direct error. Construction of the optional state may allocate
or report native errors. Every variant provides permanent Close.
The caller must end all operations and waits before destruction.
Waiting calls retain the supplied owner/buffer only for the call;
caller handles, identities and external storage must remain valid
and synchronized. No implicit cancellation, join or closure.

## 2. Readiness and admission

```mermaid
flowchart TD
    A["Validate arguments"] --> L["Acquire native mutex"]
    L --> R{"Ready or terminal?"}
    R -->|Yes| O["Apply under the same lock"]
    R -->|No| C{"Stop requested?"}
    C -->|Yes| X["operation_canceled"]
    C -->|No| D{"Deadline elapsed?"}
    D -->|Yes| T["timed_out"]
    D -->|No| W["Condition wait releases mutex"]
    W --> R
    O --> N["Notify affected waiters"]
```

All readiness predicates and state mutations use the direct object's
mutex. WaitForCondition observes readiness first, then cancellation,
then expiration. A ready predicate includes terminal states: closure,
EOF and invalid/retired subscription. Thus a ready or terminal operation
retains its native outcome even with an already requested token or past
deadline. Invalid input is rejected before waiting. A failed wait
does not transfer ownership or bytes. The locked operation does not
release the mutex between admission check and mutation. Immediate
variant calls notify after successful state changes; predicate wait
and state mutation use the same lock. Wait paths notify while locked.
One condition uses notify_all because readers, writers and event
subscriptions have different predicates. Spurious wakeups recheck
state; no fairness, starvation bound or hard time bound is promised.

Event publication waits until every active queue has capacity or the
source is closed. Subscription membership at effective admission
determines recipients; a retired full queue no longer blocks admission.
Retirement invalidates the identity, notifies, then releases the detached
queue and arbitrary payload deleters outside the lock. Subscription
creation remains immediate and may reject saturation. No automatic
dropping, overwrite, storage spill or retry of external effects.

## 3. Known progress and interruption

Write and Read transfer one admitted prefix, exactly as their direct
counterparts. WriteAll and ReadAll explicitly compose those operations
until the span is exhausted, a terminal outcome occurs, or a wait
fails. They use the same absolute OptionalDeadline and stop token
throughout. Because readiness takes precedence, a ready transfer may
proceed after expiry or cancellation; the deadline is a waiting
limit, not a hard execution deadline. An empty aggregate span is
a successful no-op. Individual empty spans remain invalid.

STransferProgress contains Transferred, Stop and Error. The count is
exact even on error. Completed and EndOfStream carry no error; Failed,
Cancelled and Expired carry the original error code. EOF is distinct
from temporarily empty. Partial data is not rolled back; the caller
advances its buffer by the recorded count. Multiple aggregate calls
can interleave between prefixes. No atomic multi-call framing or
transaction is implied.

```mermaid
sequenceDiagram
    participant P as Producer
    participant S as Waiting stream
    P->>S: WriteAll(3 bytes)
    S-->>P: Admit 2 bytes
    Note over P,S: Full, deadline expires
    S-->>P: Transferred=2, Expired, timed_out
```

## 4. Outcome versus effects

SInteractionObservation is a small optional vocabulary, not a
mandatory result or serialization format. EObservedOutcome distinguishes
success, failure, partial, cancelled, expired and indeterminate.
EObservedEffects independently records none, applied, partial or
indeterminate effects. A diagnostic does not establish either fact.
An unobserved remote outcome defaults to indeterminate rather than
failure. Callers establish these observations according to the
applicable contract. No retry, rollback, compensation, authority
change, remote transport or deduplication is implied. Local transfer
counts are known; remote reconciliation belongs to applicable future
mechanisms.

## 5. Qualification

Native tests cover bounded message ownership, ready priority,
expired and cancelled waits, close, collective publication,
retirement and reentrant deleter, known partial transfer and EOF,
concurrent progressive transfer and independent observation fields.
Latches coordinate start; an operation may become ready before it
actually blocks. Tests accept legal schedules and do not claim every
wait interleaving or general race freedom. The installed SDK uses the
public optional mechanism.

Paired prepared capacity-one workloads compare direct and waiting
messages, single-subscriber events and byte transfers against an
independent standard mutex/condition slot reference. Timing uses
seven samples, Release without IPO, with setup outside measurement.
Separate allocation instrumentation measures prepared paths and
creation costs. Ready native paths assert zero tracked allocations;
actual blocked waits can incur standard implementation allocations.
No claim of zero allocations for blocked waits, hard timing or
controlled local timing. Native system failures are not forcibly
reproduced. Existing domain benchmarks remain applicable to direct
paths.

```sh
cmake --build build/benchmarks --target ue_run_flow_control_benchmarks
cmake --build build/benchmarks --target ue_run_flow_control_allocation_benchmarks
```

[Round 46](https://github.com/GProcess/universal-engine/blob/main/development/decisions/049-flow-control.md)
records the approved contract. The [integrated execution example](execution-interaction-qualification.md)
illustrates progressive transfer, cancellation and draining after closure.
