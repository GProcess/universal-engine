# Streams

## 1. Scope

Task 048 provides an optional bounded native local byte stream in
`ue/execution/ByteStream.hpp`. A stream exchanges information
progressively; it does not impose discrete message boundaries or
event fan-out. A potentially unbounded sequence can pass through
fixed storage without complete materialization. Other representations,
transports, zero-copy segments and typed streams remain possible.
No universal stream protocol, worker, scheduler or broker is required.

```mermaid
flowchart LR
    P["Producer buffers"] -->|"Write prefix"| Q["Fixed-capacity byte FIFO"]
    Q -->|"Read prefix"| C["Consumer buffers"]
    Q -->|"Full: explicit rejection"| P
    P -->|"Close writes"| Q
    Q -->|"Drain then EOF"| C
```

## Installed byte stream declarations

Include ue/execution/ByteStream.hpp. ByteStream is a noncopyable,
nonmovable bounded native owner with no public default constructor.
All operations below are noexcept.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Static TResult<unique_ptr<ByteStream>> from size_t capacity. Zero is invalid_argument, capacity exceeding ptrdiff_t max or length limit is value_too_large, allocation failure not_enough_memory. |
| Capacity | size_t immutable byte capacity. |
| TryWrite | span<const byte>; TResult<size_t> admitted nonempty prefix. Failure admits no bytes. |
| TryRead | span<byte>; TResult<size_t> bytes copied into only the returned prefix. |
| Close | TResult<bool>; first permanent write closure true, subsequent false. |

Empty spans are invalid_argument for both direct transfers. A full
open stream returns no_buffer_space on write; empty open read returns
resource_unavailable_try_again. A closed write returns broken_pipe;
closed readers drain admitted bytes, then read succeeds with zero
(permanent EOF). System errors preserve native codes. Keep caller
buffers live and appropriately synchronized during transfer.
End all concurrent use before destruction. A prefix is not a message,
frame, all-or-nothing transaction or evidence of remote consumption.

## 2. Ownership and capacity

ByteStream is a stable noncopyable and nonmovable object. Create
returns TResult of unique_ptr; capacity is a positive byte count
and immutable. A vector of bytes is allocated during creation.
The storage is never resized during ordinary operations.
The byte bound applies to the ring, not external buffers, allocator
overhead, process resources or downstream retention.

TryWrite accepts span<const byte>; TryRead accepts span<byte>.
The caller keeps ownership of its buffers and ensures validity,
lifetime and synchronization for the duration of the call.
No caller pointer or reference is retained. The admitted prefix is
copied into the ring; the received prefix is copied into the supplied
destination. The unused suffix of a destination is unchanged.
There is no zero-copy claim. This native object is not a wire format.

## 3. Operations and errors

| Operation | Contract |
| --- | --- |
| Create(capacity) | Fallible creation of bounded storage and unique owner |
| Capacity() | Immutable byte capacity |
| TryWrite(input) | Admit min(input size, free bytes); return exact count |
| TryRead(output) | Remove min(output size, queued bytes); return exact count |
| Close() | Permanently close writes; first close true, later false |

| Failure or outcome | Meaning |
| --- | --- |
| Zero capacity or empty input/output span | invalid_argument |
| Unrepresentable capacity | value_too_large |
| Allocation failure | not_enough_memory |
| Open full write | no_buffer_space |
| Open empty read | resource_unavailable_try_again |
| Closed write | broken_pipe |
| Closed and drained nonempty read request | Successful zero count (EOF) |
| Applicable mutex lock error | Preserved native system_error code |

An empty span is invalid even after closure. Closed writes take
precedence over saturation for nonempty input. A successful write
always transfers a positive prefix. A successful read of zero bytes
is exclusively permanent EOF. Failed operations transfer no bytes
and leave caller storage unchanged. A partial write is successful,
not an error; the caller explicitly advances its input by the returned
count and decides when to retry. The caller must likewise use only
the returned output prefix. There is no implicit retry, drop, overwrite
or waiting for readiness.

```mermaid
flowchart TD
    W["TryWrite(nonempty input)"] --> C{"Closed?"}
    C -->|Yes| E["broken_pipe"]
    C -->|No| F{"Free space?"}
    F -->|No| N["no_buffer_space"]
    F -->|Yes| P["Copy available prefix"]
    P --> R["Return count"]
```

## 4. Synchronization and lifecycle

A local mutex protects the head, tail, count and closed flag.
Transfers use at most two bulk copies for a circular wrap. Index
updates are bounded by capacity without unbounded cumulative counters.
The FIFO order is the order of effective admission; bytes in a single
successful write remain contiguous in the logical sequence.
Multiple calls can interleave and multiple readers divide the
sequence. The application must synchronize any higher-level
framing or multi-call transaction. Lock acquisition may block;
there is no fairness, lock-free progress or latency bound.

```mermaid
stateDiagram-v2
    [*] --> Open
    Open --> Open: Partial write / read
    Open --> Closed: Close with pending bytes
    Open --> Drained: Close while empty
    Closed --> Closed: Read pending bytes
    Closed --> Drained: Last byte read
    Drained --> Drained: EOF
    Open --> [*]: Quiescent destruction
    Closed --> [*]: Quiescent destruction
    Drained --> [*]: Quiescent destruction
```

Close is permanent. It does not discard queued bytes, wait for
readers, stop workers or imply successful delivery. EOF is stable
after drain. The owner must end concurrent use before destruction;
destruction may discard unread bytes without claiming delivery.
There is no persistence, retransmission, acknowledgement or remote
connection semantics. Possession of bytes or access to the stream
does not confer authority to perform protected effects. Native code
is not isolated by this mechanism.

## 5. Qualification and measurements

The native suite tests zero and unrepresentable capacity, capacity
one, invalid spans, partial transfer counts and untouched output
suffixes, repeated full/empty states, closure and stable EOF.
An independent deque model verifies repeated progressive transfer
and wraparound across capacities 1 through 17, including caller input
reuse. Latch-started worker pairs cover concurrent writes, reads,
overlapping read/write and write/close races without sleep-based
oracles. These representative schedules do not prove general race
freedom. The installed SDK demonstrates partial transfer and drain.

The benchmark reference is an independent fixed vector/mutex ring
with modular indexing and standard copy operations. Both mechanisms
use a 4096-byte capacity. There are paired creation, full/empty/closed
rejection, partial and complete transfer, close, EOF and reuse cases.
Reuse sizes are 64 and 3000 bytes to exercise small transfers and
wraparound. Each batch has 32 prepared states; repeatable paths
run 64 times per state. Seven timing samples, Release without IPO,
and a separate allocation executable exclude setup and cleanup from
measured paths. Result and received content checks are included in
both workloads. Throughput counts actual bytes transferred (both
directions for reuse) and is reported in decimal MB/s; latency is
per measured path, not necessarily per individual call. Allocation
instrumentation uses a positive control, checks every observed native
creation failure point and recovery, and requires zero tracked
ordinary native allocations. Shared-runner timing is not controlled
local timing or worst-case latency; native mutex failure and general
OS exhaustion are not forcibly injected.

```sh
cmake --build build/benchmarks --target ue_run_streams_benchmarks
cmake --build build/benchmarks --target ue_run_streams_allocation_benchmarks
```

The [Round 45 record](https://github.com/GProcess/universal-engine/blob/main/development/decisions/048-streams.md)
contains STR-45-01 through STR-45-12. For waiting transfers, see
[WaitingByteStream](flow-control.md). Check the transferred count and
stop reason before deciding whether to continue a partial transfer.
