# Architecture

The engine will expose typed contracts for capabilities across domains. Providers supply
domain-specific behavior behind explicit boundaries, keeping the portable C++23 core small.
The current bootstrap provides a version API and a CLI with help and version commands. The System
Provider, daemon, and runtime controls are planned. The [capability catalog](../capabilities.md)
records implementation status, proposed identifiers, and verified platform coverage.

## Foundation design records

[ADR 0001](../decisions/0001-foundations.md) remains the project-level foundation. The subsequent
ADRs explain decisions and rationale. The specifications define planned contract requirements.

| Area | Decision | Specification |
| --- | --- | --- |
| Initial scope | [ADR 0002](../decisions/0002-initial-functional-scope.md) | [First usable release](runtime.md#first-usable-release) |
| Capability, data, and error contracts | [ADR 0003](../decisions/0003-core-contracts.md) | [Core contracts](core-contracts.md) |
| Lifecycle, execution, and supervision | [ADR 0004](../decisions/0004-runtime-and-supervision.md) | [Runtime](runtime.md) |
| Authorization, integrity, and hardening | [ADR 0005](../decisions/0005-security-architecture.md) | [Security architecture](../security/architecture.md) and [threat model](../security/threat-model.md) |

## Runtime and interfaces

**Target architecture.** Local clients reach the runtime through authenticated IPC. The runtime
uses portable core contracts and authorizes requests before invoking runtime controls or a
provider. The diagram shows logical boundaries. Process placement depends on trust and isolation
needs. See the [capability invocation sequence](../security/architecture.md#authorization-and-discovery)
for the decision order.

```mermaid
flowchart LR
    accTitle: Target runtime and provider boundaries
    accDescr: Local clients reach the runtime over authenticated IPC. The runtime authorizes provider and runtime control operations.
    client["CLI and other local clients"]
    subgraph engine ["Engine boundary"]
        ipc["Authenticated local IPC"]
        runtime["Runtime"]
        core["Portable core contracts"]
        control["Runtime controls"]
        ipc --> runtime
        runtime -->|Uses| core
        runtime -->|Authorized invocation| control
    end
    subgraph providers ["Provider boundary"]
        native["Native capabilities"]
        adapter["External adapters"]
    end
    external["Existing software, services, and hardware"]
    client --> ipc
    runtime -->|Authorized invocation| native
    runtime -->|Authorized invocation| adapter
    adapter --> external
```

- **Core.** Capability metadata, resource identity, action dispatch, and lifecycle contracts.
- **Runtime.** Provider lifecycle and workload coordination, with isolated processes where needed.
- **Transport.** Authenticated local IPC first, followed by decentralized networking with an
  optional coordinator. Keep local operation functional offline. Cloud integrations are optional.
- **Providers.** Combine native implementations and adapters for existing software, services, and
  hardware. Follow platform restrictions, permissions, licenses, and hardware limits.
- **Clients.** Design headless-first and API-first. The CLI and local API are the initial
  interfaces. Graphical interface technology remains undecided.

Develop on Windows first and keep platform-specific code behind explicit interfaces. Long-term
targets include Windows, Linux, macOS, BSD, Android, iOS, embedded systems, and other technically
feasible platforms. Actual feature availability depends on each platform's constraints and
validation. Plan minimal and full distributions so optional components can be omitted from
deployments that do not need them.

## Extension boundaries and data

The extension directions are a stable, versioned C ABI, IPC, and WebAssembly. Defined APIs should
support C++, Python, JavaScript, Lua, WebAssembly, and other languages where practical. Plan for
a public extension registry, private repositories, and installation from local sources. See the
[threat model](../security/threat-model.md#security-requirements) for trust and isolation requirements.

Follow the [runtime specification](runtime.md#first-usable-release) for configuration and rollout.
SQLite or files are the project-level persistence direction where appropriate. Local and remote
AI integrations are optional.

## Performance

Prefer event-driven work over continuous polling. Keep inactive functionality free of unnecessary
CPU, memory, thread, and storage costs. Bound resource usage, queues, and caches where relevant.
Introduce asynchronous execution, lazy loading, backpressure, and cancellation when workloads
justify them.

Measure idle CPU, resident memory, binary and installation size, startup latency, and workload
throughput. Maintain reproducible benchmarks for critical paths as they emerge. Record the OS,
hardware, compiler, build flags, active modules, workload, and method. Measure before claiming an
optimization. Label initial resource targets as aspirational and report measured results with
their benchmark conditions.

## Open design questions

The following choices require design review and explicit authorization before they are settled.
Accepted principles and proposed identifiers in the linked documents leave these details open.

| Area | Questions to resolve |
| --- | --- |
| Errors and diagnostics | Exact `Error` representation and `Result<T>` contract, public error codes, ownership, allocations, and diagnostic interfaces. |
| System Provider | Exact native data structures, field semantics, units, and handling of missing data and partial success. |
| Local transport | Native transport and IPC protocol, framing, authentication enforcement, and endpoint ownership verification. |
| Boundary data | Serialization libraries and wire representation, including lossless 64-bit integers for JavaScript clients. |
| Authorization | Exact owner and extension grants, administration, authorization enforcement, and remote authentication mechanisms. |
| Execution and performance | Concurrency implementation, shutdown and cancellation details, numeric resource budgets, and reproducible benchmarking methods. |
| Public boundaries | Public API, capability identifier stability and versioning, and extension ABI details. |
| Deployment and integrity | Packaging, distribution and update implementation, instance integration, trust policies, and security profile contents. |
