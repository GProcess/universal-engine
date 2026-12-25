# Events

## 1. Scope

Task 047 provides an optional bounded native local event source in
`ue/execution/EventSource.hpp`. An event communicates an occurrence,
rather than requesting behavior or transferring exclusive payload
ownership. The mechanism supports independent subscribers. No global
bus, broker, worker, scheduler, automatic callback, serialization,
topic name, timestamp or mandatory envelope is introduced.

```mermaid
flowchart LR
    P["Publisher"] --> S["Local source"]
    S --> A["Subscriber A FIFO"]
    S --> B["Subscriber B FIFO"]
    S --> C["Subscriber C FIFO"]
```

## Installed event declarations

Include ue/execution/EventSource.hpp. CEventPayload requires a complete
non-array object with nothrow destruction. TEventSource<T>::Event
aliases shared_ptr<const T>. The nested Subscription is a copyable
opaque identity, default constructible noexcept as absent. It owns
neither source nor pending events; destruction does not unsubscribe.
The source is noncopyable and nonmovable with no public default
constructor. All source operations below are noexcept.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Static TResult<unique_ptr<TEventSource<T>>> from size_t maxSubscriptions and per-subscription capacity. Zero is invalid_argument; overflow/length refusal value_too_large; allocation failure not_enough_memory. |
| Subscribe | TResult<Subscription>; admits an independent bounded queue. |
| Unsubscribe | Const Subscription&; TResult<size_t> discarded pending count. Invalid, foreign or stale subscription is InvalidState. |
| TryPublish | Const Event&; TResult<size_t> number of admitted subscriptions. |
| TryReceive | Const Subscription&; TResult<Event> oldest queued event for that subscription. |
| Close | TResult<bool>; first permanent closure true, subsequent false. |

Null or non-owning alias publication is invalid_argument. Owning
aliases must preserve the referenced object's lifetime. Full
subscription capacity refuses publication to all current subscribers
with no_buffer_space; zero subscribers is successful zero delivery.
Subscribe also refuses exhausted slots with no_buffer_space.
Closed publication and subscription admission return broken_pipe;
empty open receives report resource_unavailable_try_again and closed
drained receives broken_pipe. Retiring a subscription releases
its pending shared ownership outside the mutex. Published objects and
borrowed state must remain stable; close does not discard queued
events. End concurrent use before destroying the source.

## 2. Payload and subscription identity

TEventSource<T> accepts complete non-array objects with nonthrowing
destruction, including immovable objects and signal payloads. Event
is shared_ptr<const T>. Shared ownership avoids payload copying.
Const access does not prove deep immutability. The publisher must
ensure stable data, synchronized external state and a valid lifetime
for any owned alias or borrowed reference. Null and non-owning
aliasing pointers are rejected. A valid owning control block alone
cannot prove the aliased pointer is safe. Callers must not concurrently
mutate the same handle passed to an operation.

Subscription is an opaque copyable identity containing a private
shared identity allocation and a slot index. Copies do not own the
source or queued events. Default, foreign and retired identities
are invalid; old identities cannot match replacement subscriptions,
even after source destruction and address reuse. Destruction of an
identity copy does not unsubscribe. Explicit retirement is required.

```mermaid
flowchart TD
    H["Subscription copies"] --> I["Private identity"]
    Q["Active queue"] --> I
    R["Received owners"] --> E["Shared payload"]
    Q --> E
    N["Replacement queue"] --> J["New private identity"]
```

## 3. Capacity and operations

Create returns TResult of unique_ptr to a stable, noncopyable and
nonmovable source. Both capacity arguments must be positive. The
maximum source slots and theoretical pointer storage must be
representable; actual queue storage is allocated on subscription.
The source preallocates its slot vector; each queue preallocates
its circular array and identity outside the distribution mutex.
Subscribe checks eligibility before allocation and again before
insertion; it may lose a concurrent race. In-flight allocations
and externally retained identities/payloads are not bounded by the
active subscription limit. The limit counts queued owners, not
total transitive payload bytes.

| Operation | Contract |
| --- | --- |
| Create(maxSubscriptions, capacity) | Fallible creation |
| Subscribe() | New explicit identity; no history |
| Unsubscribe(subscription) | Remove and return abandoned queued count |
| TryPublish(event) | Admit to all active subscribers, return count |
| TryReceive(subscription) | Remove oldest queued shared owner |
| Close() | First close true, repeated close false |

| Failure | Error |
| --- | --- |
| Zero capacity, null or non-owning event | invalid_argument |
| Unrepresentable storage | value_too_large |
| Allocation failure | not_enough_memory |
| Subscription limit or any full active queue | no_buffer_space |
| Open empty queue | resource_unavailable_try_again |
| Closed publication/subscription or closed empty queue | broken_pipe |
| Default, foreign or retired subscription | InvalidState |
| Applicable mutex error | Preserved native system_error code |

Invalid publication arguments are rejected before closure; invalid
subscription identity before empty/closed receive. Closure precedes
saturation for valid publication. No subscriber means success with
zero recipients and no history. The caller retains its shared event
owner on every outcome.

## 4. Atomic admission and ordering

A single local mutex protects subscription membership, circular
queues and closure. Publication first checks every active queue;
if any is full, none is changed. Otherwise it copies shared owners
into empty slots and advances queue indices. No payload construction,
destruction, custom deleter or business operation runs under the
distribution lock. Ordinary publish, receive and close do not allocate
source storage. Admission cost depends on the configured maximum
slots and active subscriptions; identity lookup is indexed. Try
operations may wait for the mutex but do not wait for readiness.
No fairness, lock-free progress, time bound or global ordering is
promised.

```mermaid
flowchart TD
    P["TryPublish"] --> C{"All active queues have space?"}
    C -->|No| R["Reject all"]
    C -->|Yes| A["Admit shared owner to every active queue"]
    A --> N["Return admitted count"]
```

Each active subscription receives FIFO by effective admission
order under the mutex. Common publications share the same relative
order. Concurrent receive calls remove each queued owner once;
completion/processing order may differ. Admission, reception,
processing and business outcome are distinct. No persistence,
replay, retransmission, remote delivery or end-to-end exactly-once
guarantee. The slowest full active queue can reject a publication
for all; other strategies are separate contracts.

## 5. Retirement, close and authority

```mermaid
stateDiagram-v2
    [*] --> Open
    Open --> Closed: Close
    Open --> Open: Subscribe / Publish / Receive / Unsubscribe
    Closed --> Closed: Drain / Unsubscribe
    Closed --> [*]: Quiescent destruction
    Open --> [*]: Quiescent destruction
```

Unsubscribe removes the slot under lock, then releases the detached
queue and its shared owners outside lock. A last-owner deleter may
reenter the live source after the identity has been invalidated.
Retirement counts pending owners abandoned, not completed deliveries.
Previously received events survive. Close permanently rejects new
subscriptions and publications, but allows drain and retirement.
The owner must end all concurrent uses before destruction; remaining
queues release payloads without an active source lock. Deleters must
not reenter a source undergoing destruction. No implicit stop or join.

A subscription grants access to this local queue, not authority to
perform protected effects. Events do not establish authenticity or
permissions; applicable contracts and authority checks still apply.
This native mechanism is not isolation for untrusted code.

## 6. Qualification and measurements

The native suite covers capacity, default/foreign/stale identities,
owning aliases, zero receivers, collective rejection, FIFO wraparound,
close/drain, immovable payloads, retained ownership, reentrant
retirement deleter, concurrent publishers and receivers, and
publish/retire and publish/close races using explicit start latches.
The SDK demonstrates the public interface. Representative schedules
do not establish general race freedom.

An independent vector/mutex reference uses circular modulo indexing
and scans identity slots; the native implementation uses indexed
identity lookup and a tail index, with a preallocation eligibility
check. Compare equivalent successful workloads and saturation with
four maximum subscriptions, eight slots per queue. Separate
operation/timing translation units and allocation instrumentation,
IPO disabled, 256 prepared states per batch, seven timing samples.
Zero-recipient publication, saturation and four-subscriber reuse
repeat 64 times per state. Creation, subscription, retirement,
publication to zero/one/four, receive, saturation, reuse and close
are measured. Setup and cleanup are outside selected timing paths.
Creation and subscription fault injection cover every observed
allocation attempt and test recovery and balanced tracked storage.
Ordinary prepared native paths must have zero tracked allocations.
Measurements exclude payload allocation in prepared paths and are
shared-runner observations, not controlled latency guarantees.
Native mutex failures and general OS exhaustion are not forcibly
injected. Sanitizers do not prove absence of all data races.

```sh
cmake --build build/benchmarks --target ue_run_events_benchmarks
cmake --build build/benchmarks --target ue_run_events_allocation_benchmarks
```

The [Round 44 record](https://github.com/GProcess/universal-engine/blob/main/development/decisions/047-events.md)
contains EVT-44-01 through EVT-44-12. This is a representative
mechanism. To wait for publication or reception, see
[TWaitingEventSource](flow-control.md). For ordered bytes, see
[streams](streams.md).
