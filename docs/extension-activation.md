# Extension Activation

Task 056, M05. Optional host adapter, separate from loading and publication.
The base extension ABI 1.0 remains unchanged.

```mermaid
stateDiagram-v2
    [*] --> Loaded
    Loaded --> Loaded: pre-attempt refusal
    Loaded --> Activating: explicit approved request
    Activating --> Active: validated initialization
    Activating --> ActivationFailed: failed attempt
```

The noncopyable coordinator owns one loader and exact dependency plan.
Loading returns the canonical candidate index. No raw module or producer
instance pointer leaves the coordinator. The host can activate explicitly
after loading, once all selected required and optional relations are active.
Omitted dependencies are those already recorded in the resolved plan;
the activation adapter never silently omits a selected relation.

Activation requires fresh independent host evidence, an approving trust
policy and an explicit authorization/environment policy. A missing policy
refuses. Native code remains trusted and unconfined. The host must maintain
the established native execution environment throughout resolution and calls.
These policies do not confer an authority grant on the producer.

Activation negotiates a separate C ABI 1.0 through three canonical module
exports. Before calling the query or initialization, the host verifies
the address owner of every function. It verifies descriptor size and version.
Dynamic symbol lookup can execute native resolver code; therefore lookup
is conservatively treated as the beginning of a native attempt. Missing
exports or malformed responses fail the attempted activation permanently.
A load-only module may remain Loaded without requesting activation.

The initialization function receives a null opaque instance output owned
by the host for the call. Producer allocation and release remain entirely
within the producer. A successful response must provide non-null state.
A failed response or null successful output triggers exactly one cleanup
call; its status distinguishes confirmed contract cleanup from unconfirmed
cleanup. Neither implies rollback of arbitrary native effects. No cleanup
is called for an invalid interface, and arbitrary effects may remain.
Successful instances are retained logically in the coordinator; the host
must preserve its lifetime until safe release is defined in Task 058.
Coordinator destruction does not call native cleanup, release or unload;
producers must retain their own storage until the process exits or a future
explicit lifetime protocol applies. No forced interruption is attempted.

A coordinator-wide atomic exclusion gate refuses concurrent and reentrant
mutating requests without waiting. State snapshots use atomic values.
Host code must keep the coordinator alive during all calls and serialize
incompatible access to the same producer across separate coordinators. No global
activation registry, background worker, automatic publication, operational
invocation, deactivation or unloading is introduced.

The independent C fixtures cover load-only compatibility, valid activation,
invalid interface size and version, null successful instance, partial
initialization and confirmed/unconfirmed cleanup. The C++ consumer checks
required and selected optional dependency ordering, trust and authority
refusals, deterministic concurrent and reentrant refusal, and double
activation.

Paired benchmarks compare seven activation-only operations against a
manually orchestrated single-candidate reference using the same protected
loader, trust clone, symbol provenance checks, negotiation and producer
callbacks. Loading and setup are outside each sample, with alternating
measurement order. Timing and allocation tracking use separate executables,
verify success and expected state, and check a positive allocation control.
Allocation-failure injection checks each observed activation allocation
before native attempt and verifies retry is possible. Native producer
allocations are not comprehensively instrumented. No timing threshold
or general rollback, memory-safety or concurrency guarantee is claimed.
Full pre/post integration qualification remains required.
