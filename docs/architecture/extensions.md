# Public interfaces and extensions

**Accepted architecture** · Implementation planned where justified

[ADR 0009](../decisions/0009-public-interfaces-and-extensions.md) establishes these boundaries.
The [v0.1.0 release scope](../releases/v0.1.0.md) covers the initial C++ and local IPC interfaces.

## Public contracts

Define the public surface explicitly and keep implementation details private. Use a modern typed
C++ API. Document source compatibility. Any C++ binary compatibility guarantee needs an explicit
scope and verification. Introduce a minimal versioned C ABI when the first concrete external
integration requires it. Keep native C++ contracts independent of the C ABI, IPC protocol, and
WebAssembly interface.

Define ownership, allocation, deallocation, and lifetime at each public boundary. Catch C++
exceptions before incompatible external ABI boundaries and translate failures into the appropriate
public error representation. Version interfaces independently where needed, and document
deprecation and migration policies.

| Interface status | Guarantee to document |
| --- | --- |
| Stable | Supported compatibility scope, version policy, and deprecation and migration path |
| Experimental | Known limitations and the expectation of change during evaluation |
| Internal | Implementation-owned behavior without a public compatibility contract |

## Execution and isolation

Support explicitly trusted native in-process code, appropriately isolated external processes, and
suitable WebAssembly runtimes. Prefer isolation for third-party code. Process separation establishes
a process boundary. A sandbox requires enforceable restrictions appropriate to the code and threat
model. Reject incompatible extensions and contain failures according to the actual execution
boundary. Follow [extension trust requirements](../security/architecture.md#extension-trust-secrets-and-audit).

**Target public interfaces and isolation.** Native contracts are shared requirements for public
boundary adapters. A trusted in-process extension can use host access. External processes and
WebAssembly require their own enforced restrictions. Every applicable invocation is authorized.
The diagram shows possible boundaries, with exact ABI and sandbox designs still open.

```mermaid
flowchart LR
    accTitle: Target public interfaces and extension isolation
    accDescr: Native contracts remain independent of C ABI, IPC, and WebAssembly adapters. Dispatch checks compatibility and authorization. External execution boundaries need enforced restrictions.
    contracts["Native C++ contracts"]
    abi["Versioned C ABI when needed"]
    ipc["IPC profile"]
    wasm["WebAssembly interface when needed"]
    decision["Compatibility and authorization"]
    native["Explicitly trusted in-process code"]
    subgraph isolated ["Separately enforced execution boundaries"]
        process["Restricted external process"]
        runtime["Restricted WebAssembly runtime"]
    end
    contracts --> abi
    contracts --> ipc
    contracts --> wasm
    abi --> decision
    ipc --> decision
    wasm --> decision
    decision --> native
    decision --> process
    decision --> runtime
```

## Manifests and lifecycle

- Use declarative, versioned manifests to describe identity, compatibility, capabilities,
  permissions, dependencies, and execution. Distinguish required and optional permissions and
  declare dependencies and version constraints explicitly. Resolve dependencies when needed.
- Treat declarations as requests for explicit grants. Authorize every applicable operation.
  Introduce dynamic loading with a concrete use case. Prefer controlled restart for active
  extension updates initially. Introduce hot reload only with verified safety and lifecycle guarantees.
- Introduce language SDKs, examples, documentation, validation tools, and conformance tests
  progressively. Generate bindings from verifiable contracts where it reduces duplication. Use the
  common public interfaces for the future language without implicit or exclusive privileges.

## Registry and distribution

Use contextualized textual extension identities and verify publishers according to trust policy.
Support public registries, private registries, and local sources. Ordinary offline operation has no
public registry dependency. Use versioned packages with verifiable integrity and provenance
appropriate to risk.

Treat discovery, installation, authorization, activation, and invocation as separate steps. Verify
compatibility, integrity, and permissions before updates. Support recovery from failed updates
where feasible. Release owned resources at uninstall and apply explicit user-data retention
policies. Validate contracts, compatibility, permissions, isolation, and failure paths.

Concrete ABI, manifest and package formats, SDK and binding implementation, publisher trust,
dependency resolution, and update recovery details remain [open](overview.md#open-design-questions).
