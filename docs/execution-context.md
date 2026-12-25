# Execution Context

## 1. Scope

Task 042 adds an optional native execution context view and extends the
qualification infrastructure. Direct native calls, execution lifecycle
records and existing dynamic invocation remain independent. Context is not
a scheduler, registry, ambient thread-local state or authentication token.

## Installed execution context declarations

Include ue/execution/ExecutionContextView.hpp. ExecutionContextView
is a copyable non-owning synchronous value. Default construction is
noexcept with absent information and an empty authority scope.
The two-argument noexcept constructor accepts information::ValueView
and authority::AuthorityScopeView by value.

| Public operation | Inputs and outcome |
| --- | --- |
| Information | noexcept copy of the borrowed ValueView. |
| Authority | noexcept copy of the borrowed AuthorityScopeView. |
| Restrict | Selected AuthorityScopeView and explicit ValueView (absent by default); noexcept TResult<ExecutionContextView>. |

Restrict checks exact grant object addresses against the held scope.
Any missing address returns permission_denied; a successful selection
returns the supplied scope and supplied information, not an inherited
information value. It is not grant issuance, delegation, current
eligibility checking or a grant lifetime extension. Keep all referenced
objects and scope arrays alive and stable and externally synchronize
applicable access. Existing protected effect gates remain authoritative.

## 2. Representation and lifetime

Include `ue/execution/ExecutionContextView.hpp` and use
`ue::execution::ExecutionContextView`. A default view contains absent
information and an empty authority scope. The view borrows a read-only
native ValueView and an AuthorityScopeView. Both associations are explicit.
The native information can be an application-defined typed aggregate.
No field catalog, semantic conversion or implicit propagation is required.

```mermaid
flowchart LR
    C[ExecutionContextView] --> I[ValueView]
    C --> A[AuthorityScopeView]
    I -. borrows .-> M[Stable native metadata]
    A -. borrows .-> G[Stable held grant references]
```

Copies retain the same borrows, not owned resources. The caller must keep
the referenced information, scope arrays, grants and their definitions
alive and stable throughout synchronous use. Read-only access is not deep
immutability. Copying a view does not extend lifetime or delegate authority.
Concurrent access requires applicable external synchronization. Retaining
a view across asynchronous boundaries is not established by this task.

| Interface | Responsibility |
| --- | --- |
| Default constructor | Absent information and empty authority |
| ValueView and AuthorityScopeView constructor | Explicit borrow |
| Information() | Return the selected information view |
| Authority() | Return the selected authority scope |
| Restrict(selected, information = {}) | Check exact membership and return a restricted view or permission_denied |

The operations are nonthrowing. Restrict returns TResult of the view.
There are no new error codes.

## 3. Structural restriction

Each selected reference must refer to the exact grant object present in
the parent scope. A distinct object with the same operation or requirement
is insufficient. Empty, reordered and repeated selections are accepted.
An empty parent permits only an empty selection. A foreign object refuses
the entire selection without a partial result. Parent and child metadata
are independently selected; omitted child information is absent.

```mermaid
flowchart TD
    S[Selected references] --> M{Every object is in parent}
    M -->|Yes| R[Return borrowed restricted view]
    M -->|No| E[Return permission_denied]
    R --> P[Existing protected operation gate]
    P --> L[Current eligibility and effect checks]
```

The check is a nested membership scan: O(n*m) worst-case time for n parent
and m selected references, O(1) auxiliary storage. It does not allocate,
observe targets, invoke callbacks or establish eligibility. Revoked,
expired and moved-from objects remain subject to existing live checks.
An arbitrary trusted native caller can access authority already held
elsewhere; this view is not an isolation boundary. Explicit controlled
delegation remains a separate existing mechanism.

Example (caller-owned stable values and scopes):

```cpp
const ue::execution::ExecutionContextView parent{information, heldScope};
const auto child = parent.Restrict(selectedScope, parent.Information());
if (child)
{
    // Pass child->Authority() explicitly to the existing protected API.
}
```

## 4. Qualification infrastructure

The shared cmake/Qualification.cmake script checks exact CTest names,
required cache options and expected application/library artifacts. It
runs the applicable tests or deterministic allocation benchmark targets.
Release-only tests are selected explicitly in benchmark mode. Cache
values are parsed after the first equals sign to preserve compiler flags.

The existing eight CI jobs and three Distribution jobs are retained.
Three sanitizer jobs and three optional configuration qualification jobs
are added for MSVC, GCC and Clang. These are intended gates, not a claim
of completed remote qualification before integration. The sanitizer
configuration disables the app, benchmarks and IPO, enables warnings as
errors, and uses ASan on MSVC and ASan/UBSan with leak detection on Linux.
The installed SDK consumer is explicitly excluded from the instrumented
execution because transitive sanitizer linkage is not qualified; normal
installed SDK checks remain mandatory.

The optional configurations cover without-app, library-only and
benchmark builds. Existing without-tests qualification remains.
Allocation benchmarks check deterministic results, not runner timing
thresholds. No TSan, coverage, fuzzing or new concurrency guarantee is
introduced here.

```mermaid
flowchart TD
    PR[Pull request or main] --> CI[CI: 8 jobs]
    PR --> D[Distribution: 3 jobs]
    PR --> S[Sanitizers: 3 jobs]
    PR --> Q[Qualification: 3 jobs]
    Q --> B[Optional builds and allocation checks]
    S --> T[42 native suites per toolchain]
```

## 5. Local qualification evidence

A: 60 targeted CTest executions across six configurations, including six
installed SDK checks. B: 12 configurations, 258 CTest executions including
126 instrumented native suites and three allocation-failure tests;
33 allocation programs and three empty inventories. C1: 48 timing cases,
336 samples, 48 context allocation cases, 36 allocation programs and
three additional allocation-failure tests. C2 retains B instrumented
evidence for unchanged functional sources; it does not count new runs.
All these reported local gates passed. No sanitizer diagnostic was
reported; this does not prove universal memory safety.

The measured view size/alignment is 32/8 bytes on all three local x64
toolchains. Referenced storage is excluded. Paired native and view
workloads use equivalent observations and structural membership scans,
separate translation units and disabled IPO. Seven samples per case
measure complete paths; setup is excluded. All 48 context allocation
cases reported zero allocations, bytes and deallocations.

Median nanoseconds per path (native / context):

| Scenario | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Forward 1 | 4.364 / 5.253 | 1.742 / 2.055 | 1.285 / 1.311 |
| Forward 256 | 4.547 / 5.109 | 2.365 / 1.247 | 1.280 / 1.262 |
| Empty subset | 7.249 / 6.876 | 3.621 / 5.942 | 1.933 / 2.104 |
| Subset 1/1 | 7.512 / 6.903 | 4.342 / 4.843 | 2.284 / 2.104 |
| Reverse 16/16 | 53.657 / 59.862 | 50.980 / 49.655 | 50.771 / 46.124 |
| Last 1/256 | 78.848 / 77.027 | 75.871 / 75.494 | 73.810 / 77.275 |
| Tail 16/256 | 1120.026 / 1123.230 | 1119.871 / 1116.837 | 1054.098 / 1156.785 |
| Foreign last | 1849.451 / 1908.148 | 1202.807 / 1150.894 | 1161.396 / 1134.962 |

The workloads use distinct grant objects without asserting eligibility.
Compiler and sample variation preclude general performance guarantees.
No additional optimization is justified by these observations.
Integrated local qualification passed 448 CTest executions across six
full Debug/Release and six optional configurations, including eight
installed SDK tests. Four empty inventories and three benchmark build
regressions passed. Five packaging operations produced eleven archives
with successful profile and SDK checks. These are local results; remote
qualification and independent archive audit are separate integration gates.
For a worked example of moving an owned command across a thread boundary
while keeping the context view local, see [M04 scenario EI-01](execution-interaction-qualification.md).
The Task 042 checks alone do not qualify Q-13, Q-14 or Q-15.

## 6. Approved decisions

| ID | Contract |
| --- | --- |
| EC-39-01 | Optional native view independent of lifecycle and invocation |
| EC-39-02 | Borrowed typed information and authority scope, not authenticated identity |
| EC-39-03 | Copyable non-owning synchronous view with stable lifetime |
| EC-39-04 | Explicit per-call association; no implicit inheritance or issuance |
| EC-39-05 | Exact object membership restriction; empty, reordered and repeated references permitted |
| EC-39-06 | Explicit child information selection, absent by default |
| EC-39-07 | Structural selection is not current eligibility or delegation |
| EC-39-08 | Existing TResult, nonthrowing selection, allocation-free nested scan |
| EC-39-09 | Native, protected resource, SDK and qualification demonstrations |
| EC-39-10 | Reusable sanitizer presets and dedicated workflow with explicit SDK exclusion |
| EC-39-11 | Optional build and deterministic benchmark qualification without timing thresholds |
| EC-39-12 | English documentation, packaging and full integrated qualification |
