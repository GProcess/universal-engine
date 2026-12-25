# Messages

## 1. Scope

Task 046 provides an optional bounded native local channel in
`ue/execution/MessageChannel.hpp`. A message transfers information; a
call requests behavior and an event denotes an occurrence. Streams,
event distribution, blocking waits and advanced flow control have
separate responsibilities. No global bus, registry, broker, scheduler,
serialization, network transport or universal envelope is required.

```mermaid
flowchart LR
    P1["Producer A"] --> Q["Bounded FIFO"]
    P2["Producer B"] --> Q
    Q --> C1["Consumer A"]
    Q --> C2["Consumer B"]
```

## Installed message channel declarations

Include ue/execution/MessageChannel.hpp. CMessagePayload requires a
complete non-array object with nothrow destruction.
TMessageChannel<T>::Pointer aliases unique_ptr<T>. The owner itself
is noncopyable and nonmovable, with no public default constructor.
All operations below are noexcept.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Static TResult<unique_ptr<TMessageChannel<T>>> from size_t capacity. Zero is invalid_argument, excessive capacity value_too_large, allocation failure not_enough_memory. |
| Capacity | size_t immutable slot count. |
| TrySend | Pointer&; TResult<void>. Success empties the owner, failure preserves it. Null is invalid_argument. |
| TryReceive | TResult<Pointer>; transfers ownership of oldest queued message. |
| Close | TResult<bool>; true on first permanent close, false thereafter. |

Full open channel returns no_buffer_space; empty open receive returns
resource_unavailable_try_again. Closed sends and drained closed receives
return broken_pipe. Closing leaves previously admitted messages available.
The mutex protects queue state, not arbitrary caller-owned payloads or
the supplied pointer owner. Only pointer ownership moves under the
mutex; do not concurrently access that owner. End all concurrent use
before destruction. No remote delivery, acknowledgement or durable
persistence is implied.

## 2. Payload and ownership

TMessageChannel<T> accepts a complete non-array object type with an
accessible nonthrowing destructor. Neither copyability nor movability
of the payload is required. Native custom types and information::Value
are supported; default-deleter unique_ptr<T> owns the payload for this
particular channel. A caller can use another integration mechanism
for different ownership, storage, transport or representation needs.
The pointer is not a portable wire format. Payload memory, native
resources and referenced lifetimes remain the responsibility of the
application.

TrySend accepts a mutable lvalue unique_ptr<T>&. It empties that
owner only on successful admission. Failure preserves the same
pointer. It rejects null pointers and does not accept a temporary
owner that could be silently destroyed on failure. TryReceive
returns the uniquely owned payload. The same object is transferred,
not reconstructed or serialized. An accepted message has exactly one
owner at a time; a consumer may explicitly transfer it again.

```mermaid
flowchart LR
    P["Sender owns payload"] -->|"Admission succeeds"| Q["Channel owns payload"]
    P -->|"Rejected"| P
    Q -->|"Receive succeeds"| R["Receiver owns payload"]
    Q -->|"Quiescent channel destruction"| D["Destroy remaining payload"]
```

## 3. Channel contract

Create(capacity) returns TResult of unique_ptr to a stable-address,
noncopyable and nonmovable channel. Capacity must be positive and
representable by its storage. The circular array of owning pointers
is allocated at creation; the channel never resizes it. The limit
counts messages, not the total bytes of payloads or resources they
refer to. Capacity is immutable and can be observed while the channel
is alive. There is no engine thread, background allocation or implicit
worker created by the channel.

| Operation | Meaning |
| --- | --- |
| Create | Fallible allocation of owner and bounded storage |
| Capacity | Immutable number of slots |
| TrySend | Admit if open and a slot is available |
| TryReceive | Remove oldest accepted payload if present |
| Close | First successful close returns true, subsequent closes false |

| Failure | Error |
| --- | --- |
| Null pointer or zero capacity | invalid_argument |
| Unrepresentable storage | value_too_large |
| Creation allocation failure | not_enough_memory |
| Open full send | no_buffer_space |
| Open empty receive | resource_unavailable_try_again |
| Closed send or closed-and-drained receive | broken_pipe |
| Native mutex lock failure | Preserved system_error code |

A null send is invalid even after closure. For non-null messages,
closure takes precedence over saturation. No automatic retry,
overwrite, replacement or silent drop occurs. Try operations do not
wait for space or a message; acquisition of the local mutex may
block. No bound on lock acquisition, fairness or lock-free progress
is promised.

## 4. Synchronization and lifecycle

One local mutex protects the slots, head, tail, count and closed
state. Head and tail wrap at capacity without overflowing their
range. The occupied slots form a FIFO sequence; a free slot contains
a null pointer. Ordinary operations do not reallocate the ring.
Pointer swaps do not call payload constructors, destructors or
business operations under the channel mutex. Locking errors are
reported without changing ownership. The native mutex provides
visibility for writes sequenced before admission, through subsequent
reception. External access to the caller's owner and borrowed state
still requires its own synchronization.

```mermaid
stateDiagram-v2
    [*] --> Open
    Open --> Open: Admit or receive
    Open --> Closed: First close
    Closed --> Closed: Receive remaining payload
    Closed --> Drained: Last payload removed
    Open --> Drained: Close while empty
    Drained --> [*]: Quiescent destruction
    Closed --> [*]: Quiescent destruction
    Open --> [*]: Quiescent destruction
```

Close is permanent. It prevents further admission without deleting
queued messages. Receivers may drain them in FIFO order. Close does
not join or stop users of the channel. The owner must end all
concurrent use before destruction. The default destruction releases
unreceived payloads exactly once without an active channel lock;
it is not a delivery guarantee. Payload destructors must not
reenter an object undergoing destruction. An owner may move the
unique_ptr handle, but not the channel itself; borrowed references
must remain valid and synchronized.

## 5. Delivery, order and authority

```mermaid
sequenceDiagram
    participant P as Producer
    participant Q as Channel
    participant C as Consumer
    P->>Q: TrySend(owner)
    Q-->>P: Admission or explicit rejection
    C->>Q: TryReceive()
    Q-->>C: Unique payload or explicit failure
    C->>C: Validate contract and applicable authority
    C->>C: Process or reject, then publish the outcome separately
```

FIFO is the order of actual admission under the mutex, not the
order of attempted calls or worker scheduling. Each accepted
payload can be removed once. Reception does not prove that the
consumer has processed it, and processing order may differ from
reception order. No persistence, retransmission, acknowledgement
protocol, end-to-end exactly-once delivery or remote communication
is supplied. Possession is distinct from authority. Protected
effects still require existing contract and authority checks.
Native trusted code is not isolated by a local channel.

## 6. Qualification and measurements

The native suite checks invalid capacity, type and ownership
constraints, capacity one, exact identity transfer, retained
rejected pointers, wraparound FIFO, immovable payload destruction,
dynamic Value transfer, permanent closure and drain. Four
independent workers exercise multiple producers and consumers with
a start latch and bounded workloads independent of scheduling.
Every identity is accounted for. A separate send/close race accepts
either legal linearization; no sleep is a correctness oracle.
These representative schedules do not prove every interleaving.

The installed SDK demonstrates transfer, full rejection, close and
drain using the public header. Thread linkage is private to native
consumers and tests; ue::core acquires no mandatory thread dependency.
The separate allocation benchmark injects failure at every observed
creation allocation attempt, checks error mapping and balance of
partially created tracked storage. Native mutex lock failure and
system resource exhaustion beyond the injected allocations are not
forcibly reproduced.

Benchmarks compare an independently implemented vector/mutex FIFO
with equivalent pointer ownership, capacity and observable success
or failure. The reference uses modular indexing and the production
implementation uses separate head/tail indices. Capacity is eight,
256 states per batch; repeatable reuse and rejection paths run 64
times per state. Prepared payloads, setup and cleanup are outside
timed paths. Creation, send, receive, full/empty/closed rejection,
reuse and close have seven timing samples each. Results and identity
are checked per path. The allocation executable uses a positive
control, checks no tracked allocation on ordinary prepared native
operations and reports creation cost separately. Measurements
observe caller-thread allocations and timing on shared runners,
not total OS consumption, worst-case latency or general race freedom.

```sh
cmake --build build/benchmarks --target ue_run_messages_benchmarks
cmake --build build/benchmarks --target ue_run_messages_allocation_benchmarks
```

## 7. Relationship to the approved architecture

The [Round 43 record](https://github.com/GProcess/universal-engine/blob/main/development/decisions/046-messages.md)
contains MSG-43-01 through MSG-43-12. This is a representative
implementation of explicit native interaction, not the universal
message abstraction. Other topologies, payload ownership models,
transports and synchronization strategies remain possible.

Use the direct channel for immediate attempts. If a producer must
wait for space or a consumer must wait for a message, choose
[TWaitingMessageChannel](flow-control.md) and supply the appropriate
stop token and deadline. Successful admission still says nothing about
the recipient's processing outcome.
