# Architecture

The engine will expose typed contracts for capabilities across domains. Providers supply
domain-specific behavior behind explicit boundaries, keeping the portable C++23 core small.
The current bootstrap provides a version API and a CLI with help and version commands. PR #5
integrated the portable System Provider contract. PR #6 integrated native system reads.
PR #7 integrated [DD004](runtime.md#lifecycle-and-ownership).
`Universal::Runtime` links to Core and portable threading independently of the native provider.
Task 012 adds [DD005](registry.md) locally, pending review. Registry depends on Runtime.
SystemRegistry depends on Registry. The host chooses whether to link SystemNative.
The daemon, identity service, production grants and runtime controls are planned.
The [capability catalog](../capabilities.md) records implementation status,
identifiers, and verified platform coverage.

## Foundation design records

[ADR 0001](../decisions/0001-foundations.md) remains the project-level foundation. ADRs 0002–0005
record the initial foundation decisions. ADRs 0006–0011 build on that history with specific
choices for the first release and longer-term directions. The specifications define planned
contract requirements.

| Area | Decision | Specification |
| --- | --- | --- |
| Initial scope | [ADR 0002](../decisions/0002-initial-functional-scope.md) | [First usable release](runtime.md#first-usable-release) and [System Provider](system-provider.md) |
| Capability, data, and error contracts | [ADR 0003](../decisions/0003-core-contracts.md) | [Core contracts](core-contracts.md) |
| Lifecycle, execution, and supervision | [ADR 0004](../decisions/0004-runtime-and-supervision.md) | [Runtime](runtime.md) |
| Authorization, integrity, and hardening | [ADR 0005](../decisions/0005-security-architecture.md) | [Security architecture](../security/architecture.md) and [threat model](../security/threat-model.md) |
| Local transport and protocol | [ADR 0006](../decisions/0006-local-ipc-and-protocol.md) | [Local IPC and protocol](ipc.md) |
| Native implementation boundaries and support | [ADR 0007](../decisions/0007-platform-architecture.md) | [Platform architecture](platforms.md) |
| Performance and technology evolution | [ADR 0008](../decisions/0008-performance-and-technology-evolution.md) | [Performance](performance.md) and [technology evolution](../../CONTRIBUTING.md#technology-evolution) |
| Public interfaces and extensions | [ADR 0009](../decisions/0009-public-interfaces-and-extensions.md) | [Public contracts and ecosystem](extensions.md) |
| Long-term directions | [ADR 0010](../decisions/0010-long-term-architectural-directions.md) | [Subsystem tracks](../vision/subsystems.md) and [Universal Capability Atlas](../vision/capability-atlas.md) |
| First release and implementation strategy | [ADR 0011](../decisions/0011-first-release-and-implementation-strategy.md) | [v0.1.0 scope and qualification](../releases/v0.1.0.md) and [roadmap](../../ROADMAP.md#implementation-phases) |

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
- **Transport.** Start with [authenticated native IPC and a restricted JSON-RPC profile](ipc.md).
  Decentralized networking with an optional coordinator is a future direction. Keep local operation
  functional offline. Cloud integrations are optional.
- **Providers.** Combine native implementations and adapters for existing software, services, and
  hardware. Follow platform restrictions, permissions, licenses, and hardware limits.
- **Clients.** Design headless-first and API-first. The CLI and local API are the initial
  interfaces. Graphical interface technology remains undecided.

Develop on Windows first and validate portable features progressively on Linux. See the
[platform specification](platforms.md#support-and-validation) for current evidence, first release
targets, and longer-term feasibility targets. Plan minimal and full distributions so deployments
can select the components they need.

## Extension boundaries and data

See [public interfaces and extensions](extensions.md) for native contracts, external boundaries,
isolation, and offline distribution. Defined APIs should support C++, Python, JavaScript, Lua,
WebAssembly, and other languages where practical.

Follow the [runtime specification](runtime.md#first-usable-release) for configuration and rollout.
SQLite or files are the project-level persistence direction where appropriate. Local and remote
AI integrations are optional.

## Performance

Use the [performance specification](performance.md) for resource principles, unmeasured v0.1.0
targets, and measurement methodology. Introduce asynchronous execution, lazy loading,
backpressure, and cancellation when workloads justify them.

## Open design questions

This detailed design backlog retains choices that require design review and owner approval.
The accepted transport families, restricted JSON-RPC profile, initial UTF-8 JSON, and size-prefix
framing narrow the choices without fixing the details below.

| Area | Questions to resolve |
| --- | --- |
| Errors and diagnostics | Authorized public codes, filtering, and diagnostic interfaces remain open. PR #4 integrated the portable [`Error` and `Result<T>` contracts](core-contracts.md#portable-c-contract). DD003 defines native mappings for the System Provider. |
| System Provider | The [System Provider specification](system-provider.md) defines the portable and native contracts. DD005 covers in-process integration. IPC exposure and deployment policy remain open. |
| Local transport | Endpoint names and discovery, peer identity verification algorithms, endpoint ownership verification and impersonation defenses, prefix width and byte order, and authentication enforcement. |
| RPC and boundary data | Exact RPC methods and parameter schemas, compatibility handshake, textual correlation details, JSON library, and lossless signed and unsigned 64-bit wire representations. |
| Authorization and audit | Exact owner and extension grants, helper policy, grant enforcement and administration, remote authentication, and audit persistence, protection, and failure policy. |
| Execution and configuration | Workload concurrency, operation disconnect behavior, daemon shutdown policy, IPC acknowledgment and close semantics, operation cancellation, and configuration precedence and validation details. |
| Resources and performance | Numeric limits for messages, connections, requests, deadlines, and other resource budgets. Benchmark harnesses, reproducibility details, and regression thresholds. |
| Public boundaries and extensions | Public API and ABI contracts, identifier stability and versioning, WebAssembly interface, manifest and SDK design, and extension lifecycle contracts. |
| Deployment and integrity | Packaging, artifact verification, distribution and update implementation, trust policies, and security profile contents. |
| Future subsystems | Review subsystem-specific questions as their [design tracks](../vision/subsystems.md#dedicated-design-tracks) progress. |
