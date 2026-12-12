# Roadmap

## Current state and release milestone

The repository bootstrap provides the build and test setup, library version API, CLI help and
version commands, and foundation documentation. PR #4 integrated the portable error and result
contracts and PR #5 integrated the portable [System Provider contract](docs/architecture/system-provider.md).
PR #6 integrated Windows x64 and Linux x64 native C++ reads. PR #7 integrated the
[portable runtime lifecycle](docs/architecture/runtime.md#lifecycle-and-ownership).
The first usable release target is
[Universal Engine v0.1.0](docs/releases/v0.1.0.md), targeting Windows x64 and Linux x64.
[In-process provider activation and dispatch](docs/architecture/registry.md) were integrated through PR #8.
The foreground daemon and runtime controls are planned.

## Implementation phases

1. **Foundation completion.** PR #3 completed Task 007.1, including the foundation documentation,
   the initial [Capability Atlas](docs/vision/capability-atlas.md), and Task 007 review follow-up.
2. **Core contracts.** PR #5 integrated the portable System Provider contract and shared tests.
   PR #6 integrated the native implementation and platform verification from Task 010.
3. **Runtime and security.** Review [Task 012.1](docs/design/DOC001.md). Add local identity,
   authorization policy, and security audit events. Deliver foreground operation and daemon shutdown.
4. **Communication.** Define minimal transport contracts. Add Named Pipes and Unix Domain Sockets,
   framing and resource limits, JSON serialization, the restricted JSON-RPC profile, protocol
   compatibility verification, and IPC security tests.
5. **Functional integration.** Expose authorized dispatch and discovery over IPC.
   Add CLI commands and JSON output, runtime logging control, shutdown invocation, and configuration.
6. **Release qualification.** Run end-to-end tests, fault injection, security review, and relevant
   sanitizer and fuzzing validation. Record the performance baseline, verify portable packaging,
   document usage and limits, and obtain owner approval for v0.1.0.

**Planned milestone dependencies.** Foundation decisions guide the first slices. Core, runtime,
and communication work converge in functional integration, which provides the engine qualified
for release. This is logical sequencing. A vertical slice can cross phases as soon as its
contracts and dependencies are ready.

```mermaid
flowchart LR
    accTitle: Target dependencies for the v0.1.0 milestone
    accDescr: Foundation decisions guide contracts. Core, runtime, and communication work come together through vertical slices before release qualification.
    foundation["1 Foundation completion"]
    core["2 Core contracts"]
    runtime["3 Runtime and security"]
    communication["4 Communication"]
    integration["5 Functional integration"]
    qualification["6 Release qualification"]
    foundation --> core
    core --> runtime
    core --> communication
    runtime --> integration
    communication --> integration
    integration --> qualification
```

## Initial work items

| Task | Scope | Status |
| --- | --- | --- |
| 007 | Foundation Design Specification | Completed through PR #2 |
| 007.1 | Foundation Design Supplement | Completed through PR #3 |
| 008 | Error and Result Contracts | Completed through PR #4 |
| 009 | System Provider Contracts | Completed through PR #5 |
| 010 | Native System Provider | Completed through PR #6 |
| 011 | Runtime Lifecycle | Completed through PR #7 |
| 012 | Registry and provider activation | Completed through PR #8 |
| 012.1 | Documentation and traceability | Pending integration |

Keep later numbering flexible and adjust the order using reviewed requirements and actual
dependencies. Expand the [Capability Catalog](docs/capabilities.md) and validation as features land.
Use [open design questions](docs/architecture/overview.md#open-design-questions) to identify decisions
needed before implementation and [subsystem tracks](docs/vision/subsystems.md) to plan later work.
