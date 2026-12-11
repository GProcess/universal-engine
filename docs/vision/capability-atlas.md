# Universal Capability Atlas

**Prospective domain map** · Illustrative opportunities

The Atlas records potential domains, integration approaches, and constraints. A concrete proposal
with a contract and reviewable status belongs in the [Capability Catalog](../capabilities.md).
The Runtime Registry describes capabilities offered by a running engine instance, subject to
availability and authorization. Follow the [core contracts](../architecture/core-contracts.md#capabilities-and-resources)
for registry semantics.

## Initial domain map

Every row is exploratory. The entries describe possible work and carry no release or support
commitment. The [System Provider entries](../capabilities.md#planned-foundation-capabilities)
are tracked separately as planned contracts.

| Domain family | Illustrative opportunity or approach | Constraints to investigate |
| --- | --- | --- |
| Operating systems and hardware | Native adapters for inventory, health, and allowed system operations | OS semantics, hardware access, privileges |
| Firmware, drivers, and devices | Vendor or native management interfaces | Signing, device compatibility, administrator consent |
| Storage, filesystems, backup, and synchronization | Filesystem adapters or integrations with existing backup tools | Data loss risk, locking, consistency, retention |
| Data management, databases, and knowledge systems | Connectors for import, query, metadata, or indexing | Schema mapping, freshness, privacy, portability |
| Networking and telecommunications | Visibility through native or provider APIs | Network permissions, topology, protocol differences |
| Development tools, languages, and compilers | Tool adapters for builds, tests, and diagnostics | Toolchain versions, isolation, reproducibility |
| Infrastructure, cloud, and orchestration | Connect to deployment or service APIs | Credentials, quotas, offline boundaries, effects |
| Virtualization, containers, and emulation | Adapter-based inventory and lifecycle operations | Host support, isolation limits, resource budgets |
| Security, identity, privacy, and integrity | Integrate authorized identity or artifact verification services | Trust roots, consent, data minimization |
| Artificial intelligence | Optional model and planning adapters | Deterministic validation, permissions, data exposure |
| Automation and workflows | Inspectable plans and resumable operations | Idempotency, cancellation, compensation limits |
| Media, creative tools, audio, video, and graphics | Integrate metadata readers or existing production tools | Codec licensing, large payloads, acceleration support |
| Gaming and game development | Connect to authorized build or project tooling | Platform rules, licenses, boundaries of access |
| Productivity and collaboration | Integrate approved document or collaboration services | Access scope, data policies, provider limits |
| IoT, robotics, embedded, and physical systems | Device discovery or controlled integration through native gateways | Timing, safety constraints, stop mechanisms |
| Science, mathematics, engineering, and simulation | Adapters for specialist computation or simulation tools | Units, numeric fidelity, reproducibility, licensing |
| Business, finance, education, healthcare, industrial, and administrative integrations | Domain connectors for authorized data exchange or workflow assistance | Applicable rules, sensitive data, auditability, safety |

## Extending the Atlas

Add new or user-defined domains where useful. Record the opportunity, possible integration
approach, known constraints, and design status. Link evidence and the relevant
[design track](subsystems.md#dedicated-design-tracks) as they become available. Add a catalog
entry when a concrete contract or support decision needs tracking. Maintain the Atlas as
documentation during this phase.
