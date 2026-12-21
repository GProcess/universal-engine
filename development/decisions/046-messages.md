# Round 43 — Messages (Task 046)

Status: all twelve decisions approved by the maintainer on 2026-12-21.
The representative implementation is submitted for qualification in the
Task 046 pull request. Consult its evidence and integrated main revision
for the actual completion status.

Base: 68f0d2dfa08e54feb2aa8c668bd1f7607cd37d17. Task 045 was integrated in PR 34.
Resume implementation on this branch rather than asking for Round 43
approval again. Follow AGENTS.md and the active development workflow.

| Decision | Approved contract |
| --- | --- |
| MSG-43-01 | Optional independent native local channels. No mandatory broker, global bus, registry, scheduler, protocol, transport or serialization. |
| MSG-43-02 | Generic native typed messages, including compatible custom objects and information::Value. No mandatory envelope, timestamp, identity or header. |
| MSG-43-03 | Explicit unique ownership transfer using std::unique_ptr<T> for this representative channel. Failed send retains the caller's ownership. No payload construction, destruction or business operations under the channel mutex. Pointer ownership is not a universal message representation; payload allocations remain separate. |
| MSG-43-04 | Explicit positive capacity, preallocated circular FIFO storage. No structural reallocation on ordinary operations. Bound message count, not total transitive payload bytes. |
| MSG-43-05 | Multiple producers and consumers with a local mutex. Each accepted message can be removed by one successful receive. No fairness, lock-free, wait-free or real-time promise. |
| MSG-43-06 | Provisional TMessageChannel<T>, stable address, noncopyable and nonmovable, explicit fallible Create(capacity) returning an owning handle, TrySend(message), TryReceive(), Capacity(), Close(). Try operations do not wait for readiness but may wait for the mutex. Deferred blocking/cancellable waits and advanced backpressure belong to Task 049. |
| MSG-43-07 | Full: no_buffer_space; open empty: resource_unavailable_try_again; closed for send or closed-and-drained receive: broken_pipe; null message or zero capacity: invalid_argument; unrepresentable capacity: value_too_large; allocation failure: not_enough_memory. Applicable native lock errors retain their native code. No silent loss, overwriting or automatic retry; failed send retains the object. |
| MSG-43-08 | Permanent idempotent close, no reopening, queued messages remain receivable FIFO. Caller must end all concurrent uses before destruction; remaining payloads are destroyed without an active channel lock and without a delivery claim. |
| MSG-43-09 | FIFO by effective admission order, not producer invocation time or completion order. Admission, reception, processing and outcome are distinct. No persistence, retransmission, remote acknowledgement or end-to-end exactly-once promise. |
| MSG-43-10 | No implicit authority propagation, escalation or isolation of untrusted native code. Possession is distinct from authority; protected effects retain their applicable validation and authority checks. |
| MSG-43-11 | Deterministic positive, negative, boundary, ownership, move-only payload, wraparound, saturation, retained rejected payload, closure/drain, concurrency and destruction tests. Inject allocation failures where reliably feasible; disclose limitations. |
| MSG-43-12 | Paired equivalent standard-reference benchmarks for create, allocations, transfers, reception, rejection and reuse; installed SDK example, canonical English documentation with useful diagrams, applicable full technical qualification and autonomous integration. No product version advance. |

## Next authorized action

Implement the representative optional native channel, tests, benchmarks,
SDK demonstration, packaging inventory, canonical documentation and
roadmap/continuity updates as a coherent Task 046 candidate. Read relevant
canonical source and contracts first. Do not mark the task completed on
main until qualification and integration gates pass. No additional
approval of the above contracts is required. Event distribution (047),
streams (048), and advanced flow control/failure semantics (049) remain
separate. No new development product or post-V1 scope.

The exact API signatures and implementation details remain subject to
these approved invariants and normal review. No implementation or CI
result is claimed by this approval record alone.
