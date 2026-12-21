# Round 52 — Extension Activation

Task 056. Maintainer approval: ACT-52-01 through ACT-52-12, 2026-12-21.

| ID | Approved decision |
| --- | --- |
| ACT-52-01 | Optional host coordinator owns loaded modules and associates them with the exact dependency plan; no mandatory global registry. |
| ACT-52-02 | Separately versioned C activation ABI; preserve the base ABI 1.0 descriptor and load-only compatibility. |
| ACT-52-03 | Resolve only from the corresponding loaded module; validate version, size and function provenance; no raw native pointers in public host API. |
| ACT-52-04 | Loaded, Activating, Active, ActivationFailed; pre-attempt refusal leaves Loaded unchanged; no partial operational state. |
| ACT-52-05 | Explicit synchronous host activation, possibly deferred; no implicit activation or permanent worker. |
| ACT-52-06 | Required and selected optional dependencies must be active; omission needs explicit decision and coherent resolution. |
| ACT-52-07 | Current trust and authorization before activation interface execution; default refusal, no automatic authority, trusted non-isolated native code only. |
| ACT-52-08 | Opaque producer-owned instance state, producer allocation and release; host noncopyable logical ownership; no cross-allocator release or implicit duplication. |
| ACT-52-09 | Structured failure and incomplete initialization cleanup; distinguish confirmed cleanup and potential residual effects; no general rollback or automatic unloading. |
| ACT-52-10 | Refuse incompatible concurrent/reentrant activation, double activation and automatic retry after a native attempt; no forced interruption. |
| ACT-52-11 | No contribution publication or operational invocation; publication in Task 057, deactivation/quiescence/release in Task 058. |
| ACT-52-12 | Independent Windows/Linux fixtures, success and refusal, invalid interface, dependencies, states, repeat, partial failures and cleanup, injected allocations, installed SDK and paired benchmarks; complete pre/post qualification. |

Candidate implementation and qualification evidence are tracked by the task PR.
