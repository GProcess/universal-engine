# Execution Lifecycle

## 1. Scope

Task 041 introduces an optional local native record of one execution.
It does not own, schedule, start or stop the underlying work.
Direct native behavior and existing dynamic invocation remain unchanged.
The trusted mechanism responsible for the execution establishes the facts
recorded here.

## Installed lifecycle declarations

Include ue/execution/ExecutionLifecycle.hpp. EExecutionState is a
scoped uint8_t enum: Requested, Accepted, Pending, Running, Rejected,
Terminated. ExecutionLifecycle is default constructible noexcept in
Requested state and is neither copyable nor movable nor assignable.

| Public operation | Result or permitted transition |
| --- | --- |
| State | noexcept EExecutionState by value. |
| IsTerminal | noexcept bool, true for Rejected or Terminated. |
| Accept | Requested to Accepted. |
| Reject | Requested to Rejected. |
| MarkPending | Accepted to Pending. |
| Start | Accepted or Pending to Running. |
| Terminate | Accepted, Pending or Running to Terminated. |

Every transition returns noexcept TResult<void>; other source states
return InvalidState without changing the state. The object records
facts supplied by the responsible mechanism, not ownership or execution
of work. Terminate requires the actual end of the work, not simply
a stop request or timed-out observation. Concurrent access involving
a write requires external synchronization. Terminal state does not
establish business success or effect rollback.

## 2. State and transitions

The initial state is Requested. Rejected and Terminated are terminal.
Pending is optional. Terminated means that an accepted execution has
actually ended, including a confirmed end before business code starts.

```mermaid
stateDiagram-v2
    [*] --> Requested
    Requested --> Accepted: Accept
    Requested --> Rejected: Reject
    Accepted --> Pending: MarkPending
    Accepted --> Running: Start
    Accepted --> Terminated: Terminate
    Pending --> Running: Start
    Pending --> Terminated: Terminate
    Running --> Terminated: Terminate
    Rejected --> [*]
    Terminated --> [*]
```

| State | Accept | Reject | MarkPending | Start | Terminate |
| --- | --- | --- | --- | --- | --- |
| Requested | Accepted | Rejected | - | - | - |
| Accepted | - | - | Pending | Running | Terminated |
| Pending | - | - | - | Running | Terminated |
| Running | - | - | - | - | Terminated |
| Rejected | - | - | - | - | - |
| Terminated | - | - | - | - | - |

A dash denotes a refused transition. All eight allowed transitions and
22 refused combinations are covered by the independent test matrix.
Refused transitions return InvalidState without changing the state.
Repeated operations are not silently accepted.

## 3. Native interface and lifetime

Include `ue/execution/ExecutionLifecycle.hpp` and use
`ue::execution::ExecutionLifecycle`. The five named mutation operations
return `TResult<void>`. `State()` returns an independent enum value;
`IsTerminal()` is derived from the current state.

The record is noncopyable and nonmovable. Its owner preserves its lifetime.
It has no reset, global identity, registry, reference counting or implicit
termination on destruction. It does not own execution resources.
All public operations are nonthrowing. Concurrent access involving a write
requires external synchronization. No thread visibility or wait guarantee
is supplied by the record.

## 4. Outcome, effects and authority

Execution state is independent of observed outcomes, effects and observer
waiting state. Termination does not establish success, rollback or absence
of effects. A cancellation request or expired wait does not establish
actual termination. Acceptance does not grant authority. Existing protected
effect admission and enforcement mechanisms remain applicable.

To run work on a thread, use an [execution worker](concurrent-execution.md).
To observe a result, use a [completion channel](asynchronous-completion.md).
To request a stop or bound a wait, see [cancellation and deadlines](cancellation-temporal-semantics.md).
Changing a lifecycle record alone performs none of those operations.
The [integrated M04 scenarios](execution-interaction-qualification.md)
exercise these mechanisms together, including completion before worker exit.

## 5. Qualification

The local lifecycle tests cover the complete transition matrix, state
preservation, terminal classification, independent snapshots and records,
immediate and deferred paths, termination before start, and compile-time
ownership and nonthrowing operations. The installed SDK example checks
a refused start and an accepted, pending, running, terminated path.

The targeted local matrix passed 48 CTest executions across MSVC, GCC and
Clang, Debug and Release, including six installed SDK tests. Seven targeted
suites per compiler passed 21 instrumented CTest executions: MSVC ASan,
GCC and Clang ASan/UBSan with leak detection enabled. No sanitizer diagnostic
was reported. These results do not prove universal memory safety or
concurrent behavior. Full integrated builds, optional configurations,
benchmark build regression and distribution qualification are separate
integration gates.

## 6. Performance and allocation observations

Release workloads use a guarded native reference with the same result and
state observations, and a tracked lifecycle implementation. The benchmark
uses runtime spans, separate translation units and disabled IPO.
Seven timing samples of 1,048,576 paths per case were recorded on each compiler.
The table reports median nanoseconds per complete path, native / tracked.

| Path | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Immediate | 6.335 / 6.580 | 5.960 / 4.788 | 6.209 / 5.638 |
| Deferred | 7.579 / 9.248 | 7.414 / 6.352 | 7.397 / 7.327 |
| Mixed refusals | 26.873 / 27.597 | 28.900 / 26.654 | 24.724 / 23.489 |
| Rejected | 11.065 / 11.846 | 11.341 / 10.230 | 10.283 / 10.182 |

The local compilers were MSVC 19.51.36260.0, GCC 16.2.1 and Clang 22.1.8.
The observed record size and alignment were both one byte in all six normal
configurations. These are measurements, not portable ABI guarantees.
Across 24 warmed allocation series of 1,000 paths each, no ordinary tracked
new/delete allocations or deallocations were observed; three positive
instrumentation controls passed. The measurement excludes first-use and
untracked allocation mechanisms. Timings include construction, dispatch
and observation checks, not isolated transition latency. Differences between
the implementations do not establish universal performance rankings.
No speculative optimization follows from these measurements.

## 7. Decision traceability

| Decision | Established scope |
| --- | --- |
| EL-38-01 | Optional native local record |
| EL-38-02 | Independent state, outcome, effects and observer waiting |
| EL-38-03 | Six states, two terminal states |
| EL-38-04 | Eight allowed transitions, no reset |
| EL-38-05 | Named operations, exact InvalidState on refusal |
| EL-38-06 | Explicit lifetime, noncopyable and nonmovable |
| EL-38-07 | External synchronization |
| EL-38-08 | Existing result/error model, nonthrowing operations |
| EL-38-09 | No execution or implicit authority |
| EL-38-10 | Separate subsequent execution concerns |
| EL-38-11 | Exhaustive tests, SDK, benchmarks and applicable instrumentation |
| EL-38-12 | Existing C++23, packaging, documentation and integration workflow |

See [Operational Architecture](operational-architecture.md),
[Implementation Architecture](implementation-architecture.md),
[Error Semantics](error-semantics.md), [SDK Integration](sdk-integration.md)
and [Roadmap](roadmap.md).
