# Roadmap

## Current state and release milestone

The repository bootstrap provides the build and test setup, library version API, CLI help and
version commands, and foundation documentation. The portable error and result contracts are
implemented and pending integration. The first usable release is
[Universal Engine v0.1.0](docs/releases/v0.1.0.md), targeting Windows x64 and Linux x64.
The System Provider, foreground daemon, and runtime controls are planned.

## Implementation phases

1. **Foundation completion.** PR #3 completed Task 007.1, including the foundation documentation,
   the initial [Capability Atlas](docs/vision/capability-atlas.md), and Task 007 review follow-up.
2. **Core contracts.** Review and integrate the `Error` and `Result<T>` implementation. Design the
   System Provider contracts and implement native Windows and Linux providers with shared and
   platform-specific contract tests.
3. **Runtime and security.** Add lifecycle, provider activation, local identity, authorization
   policy, and security audit events. Deliver foreground operation and graceful shutdown.
4. **Communication.** Define minimal transport contracts. Add Named Pipes and Unix Domain Sockets,
   framing and resource limits, JSON serialization, the restricted JSON-RPC profile, protocol
   compatibility verification, and IPC security tests.
5. **Functional integration.** Connect authorized dispatch to the System Provider and discovery.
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
| 008 | Error and Result Contracts | Implemented, pending integration |
| 009 | System Provider Contracts | Planned |
| 010 | Native System Provider | Planned |
| 011 | Runtime Lifecycle | Planned |

Keep later numbering flexible and adjust the order using reviewed requirements and actual
dependencies. Expand the [Capability Catalog](docs/capabilities.md) and validation as features land.
Use [open design questions](docs/architecture/overview.md#open-design-questions) to identify decisions
needed before implementation and [subsystem tracks](docs/vision/subsystems.md) to plan later work.
