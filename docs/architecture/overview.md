# Architecture

The engine will expose typed contracts for capabilities across domains. Providers supply
domain-specific behavior behind explicit boundaries, keeping the portable C++23 core small.
The [foundations ADR](../decisions/0001-foundations.md) records accepted decisions. The current
bootstrap provides a version API and a CLI with help and version commands. The following sections
describe the target design.

## Runtime and interfaces

**Target architecture.** Local clients reach the runtime through authenticated IPC. The runtime
uses portable core contracts and authorizes requests before invoking native capabilities or
external adapters. The diagram shows logical boundaries. Process placement depends on trust and
isolation needs.

```mermaid
flowchart LR
    accTitle: Target runtime and provider boundaries
    accDescr: Local clients reach the runtime over authenticated IPC. The runtime uses core contracts and invokes providers after authorization.
    client["CLI and other local clients"]
    subgraph engine ["Engine boundary"]
        ipc["Authenticated local IPC"]
        runtime["Runtime"]
        core["Portable core contracts"]
        ipc --> runtime
        runtime -->|Uses| core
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

Use TOML for configuration and SQLite or files for persistence where appropriate. Local and
remote AI integrations are optional. The transport protocols, extension API details, concurrency
model, and distribution contents require separate design decisions as concrete needs arise.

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
