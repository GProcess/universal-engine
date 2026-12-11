# ADR 0005 Security architecture

**Accepted design direction** · Implementation planned

## Decision

Use trusted operating system identity for local callers initially, with an explicit, limited
owner policy and direct grants. Authorize each operation before execution and deny by default.
Add stronger application identity and richer policy models when justified. Design mutual
cryptographic peer authentication with distributed networking.

Keep the daemon unprivileged by default and separate optional privileged operations. Give every
extension explicit least-privilege grants and enforce isolation for untrusted code. Treat engine
integrity, release provenance, and security audit events as separate responsibilities. Build
toward stronger assurance through layered controls and progressive security profiles.

## Rationale and consequences

Operating system identity is a practical starting point for the current-user release. It leaves
applications running under the same identity inside the same initial caller trust boundary.
Least privilege and explicit separation limit the consequences of faults and unnecessary access.
Claims about protection and assurance require evidence for the relevant deployment and profile.

The [security architecture](../security/architecture.md) specifies the planned controls. The
[threat model](../security/threat-model.md) records assumptions, limits, and verification priorities.
Review the [open design questions](../architecture/overview.md#open-design-questions) before
selecting enforcement or integrity mechanisms. This decision refines [ADR 0001](0001-foundations.md).
