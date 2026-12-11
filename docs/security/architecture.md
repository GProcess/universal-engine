# Security architecture specification

**Accepted design requirements** · Implementation planned

[ADR 0005](../decisions/0005-security-architecture.md) records the security decisions. The
[threat model](threat-model.md) describes the assets, trust assumptions, and limits these
controls address. High security assurance is a design objective. Claims about protection,
product equivalence, certification, or compliance require verification in the applicable scope.

## Identity and transport

Obtain local caller identity from trusted operating system mechanisms associated with the local
transport. Start with OS user identity. It cannot distinguish every application running under
that user. Add stronger application identity when a use case needs it. Define native transport,
framing, authentication enforcement, and endpoint ownership verification before exposing the
local interface. Design mutual cryptographic remote authentication with distributed networking.

## Authorization and discovery

- Start with direct grants and an explicit, limited owner policy for the current OS user. Deny
  other access by default. Introduce role-based and attribute-based controls when justified.
- Authorize every operation before provider or runtime execution. Fail closed if identity,
  permissions, or their applicability are uncertain. Apply restrictions by resource and context
  when the contract needs them. Require the permissions for every effect of an aggregated
  operation, and evaluate any permitted partial result under its contract.
- Restrict and audit permission administration. Filter discovery when capability metadata or
  availability would disclose restricted information. Add stronger authorization or confirmation
  for sensitive operations when justified.
- Bound connections, requests, inputs, and workloads. Review the trust model and controls before
  enabling a network listener by default.

**Target capability invocation.** The engine establishes identity and authorizes the requested
effects before executing an operation. A denied or uncertain request ends at the engine. A
permitted request reaches a provider or a runtime control operation, and the engine filters the
result for the caller. The sequence describes the decision order, with mechanisms still open.

```mermaid
sequenceDiagram
    accTitle: Target capability invocation and authorization
    accDescr: The engine checks identity and grants before invoking an operation. Denied or uncertain requests stop at the engine.
    participant C as Local client
    participant E as Engine trust boundary
    participant O as Provider or runtime operation
    C->>E: Request a capability operation
    Note over E: Establish OS identity and authorize the requested effects
    alt Denied or uncertain identity or permission
        E-->>C: Filtered denial
    else Explicit authorization
        E->>O: Execute authorized operation
        O-->>E: Outcome
        E-->>C: Filtered outcome
    end
```

## Privilege separation

Keep the daemon unprivileged by default. Place any privileged helper in a separate, minimal,
optional component that exposes only explicit operations. Require explicit installation and
appropriate administrator consent for privileged components. Follow platform signing rules and
use restricted interfaces, strict input validation, and specialized testing. Preserve native OS
protections.

Consider user-mode system extensions when justified. Specialized kernel components remain an
optional future direction only where safer alternatives are insufficient. Apply the same explicit
installation, consent, signing, interface, and testing requirements to privileged extensions.

**Target privilege separation.** Ordinary capability work stays in the unprivileged domain. An
authorized operation that truly needs elevated access may cross a separate helper boundary through
an explicitly allowed operation. The helper is an optional deployment choice.

```mermaid
flowchart LR
    accTitle: Target privilege separation
    accDescr: An unprivileged engine handles ordinary operations. A separate optional helper can perform explicitly allowed privileged operations.
    caller["Authenticated local client"]
    subgraph normal ["Unprivileged domain"]
        daemon["Engine authorization boundary"]
        ordinary["Ordinary provider or runtime operation"]
        daemon -->|Authorized| ordinary
    end
    subgraph privileged ["Separate optional privileged domain"]
        helper["Minimal privileged helper"]
        resource["Protected OS resource"]
        helper -->|Explicit operation| resource
    end
    caller --> daemon
    daemon -->|Authorized privileged operation| helper
```

## Extension trust, secrets, and audit

Require explicit least-privilege grants for every extension. A permission declaration describes
requested access. An authorization decision applies actual grants to an operation. Enforced
isolation restricts code through a process boundary or suitable sandbox. Admit native extensions
in process only when explicitly trusted. Document their actual access because their code can use
the privileges of the host process. The grant and enforcement mechanisms remain open.

Use established secret storage mechanisms. Keep secrets out of ordinary logs and redact them
from audit records. Keep security audit events independent of ordinary logging thresholds,
including `off`. Retain the opt-in telemetry policy from [ADR 0001](../decisions/0001-foundations.md).

## Integrity and assurance

- Evolve the threat model as the attack surface changes. Apply defense in depth through safe C++,
  explicit ownership, bounded operations, and strict input validation. Enable relevant compiler and
  linker protections where supported and verified. Add sanitizers and dynamic analysis progressively.
  Fuzz parsers, protocols, and critical trust boundaries as those interfaces are introduced.
- Plan signed official distributions and verifiable manifests while allowing independent custom
  builds. Verify components according to trust policy and release risk. Add provenance, software
  bills of materials (SBOMs), and reproducible builds where feasible. Design authenticated updates,
  version policies, and secure recovery using established cryptographic implementations.
- Prevent or detect unauthorized modifications within the stated threat model. Reject or isolate
  components after integrity failures and terminate when engine integrity is compromised. Consider
  hardware-backed trust and attestation only when deployment needs justify them.
- Collect only what targeted security checks require. Avoid unnecessary permanent surveillance.
  Respect OS protections and authorized security tools. Preserve transparency, privacy, consent,
  and authorized owner control.
- Introduce Standard, Hardened, and High Assurance profiles progressively. Higher profiles must
  strengthen the baseline. Fundamental security controls apply in every profile. Define profile
  boundaries with evidence and measure the performance and resource cost of security controls.
- Require regular security reviews and tests, with independent audits before critical deployments.
  Use the relevant guidance from [NIST SSDF](https://csrc.nist.gov/projects/ssdf),
  [SLSA](https://slsa.dev/spec/), [OWASP](https://owasp.org/), [MITRE CWE](https://cwe.mitre.org/),
  and each supported platform as references.

**Target defense in depth.** Build-time verification and distribution trust complement runtime
identity, authorization, isolation, and integrity response. Targeted auditing and assurance work
provide evidence about those layers. The diagram groups controls across the software lifecycle.

```mermaid
flowchart LR
    accTitle: Target defense in depth
    accDescr: Build verification, distribution trust, runtime enforcement, integrity response, and assurance are complementary layers.
    layers["Layered security controls"]
    build["Safe C++ and verified build protections"]
    supply["Artifact verification and authenticated updates"]
    access["Identity, authorization, and privilege separation"]
    contain["Isolation and integrity failure response"]
    review["Targeted audit, testing, and independent review"]
    profiles["Progressively stronger profiles"]
    layers --> build
    layers --> supply
    layers --> access
    layers --> contain
    layers --> review
    profiles -->|Strengthen| layers
```

Exact enforcement, integrity, distribution, and deployment mechanisms remain in
[open design questions](../architecture/overview.md#open-design-questions).
