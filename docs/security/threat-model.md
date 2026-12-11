# Initial threat model

The bootstrap exposes local CLI help and version commands. Daemon, IPC, extension loading,
network listeners, and credential storage are planned. This document guides the design of those
subsystems as they are introduced.

## Assets and trust boundaries

Protect credentials, personal data, command execution, configuration, extension integrity, and
availability. Treat remote peers, external applications, imported data, and third-party extensions
as potentially untrusted. Document the identity, permissions, and data that cross each boundary.

Consider unauthorized invocation, privilege escalation, malicious plugins, dependency compromise,
path traversal, replay, resource exhaustion, and sensitive log disclosure. Document trust
boundaries and test the relevant abuse cases for each new subsystem.

## Security requirements

- Use secure defaults and least privilege. Keep the daemon unprivileged. Use minimal privileged
  helpers only for operations that require them. Keep operating-system security protections enabled.
- Authenticate clients on local IPC and explicitly authorize each requested operation before
  invoking a provider. Deny by default and test that denied requests never reach the provider.
  Extend this model to remote peers. Enable a network listener by default only after its trust
  model is defined and its controls are reviewed.
- Require explicit, least-privilege grants for every extension, including trusted native
  extensions. Isolate untrusted extensions in separate processes or a suitably restricted
  WebAssembly runtime. Document the trust assumptions for in-process native code.
- Validate and bound untrusted inputs. Bound queues and other resources at risk of exhaustion.
- Protect secrets and credentials in storage, transit, and logs. Use established cryptographic
  implementations. As the relevant features land, verify update signatures and redact secrets
  from audit records.
- Keep external telemetry off by default and require explicit opt-in. Support local operation
  without a cloud service.

## Extension permissions and trust

- **Permission declarations.** An extension declares the access it requests. A declaration gives
  the host information for a decision.
- **Authorization decisions.** The host explicitly grants the minimum access the extension needs.
  An operation proceeds only when the applicable authorization permits it.
- **Enforced isolation.** A process or restricted runtime confines access at the relevant
  boundary. Native code running in process inherits the host process's available privileges.
- **Trust assumptions.** The decision to admit an in-process extension assumes its code can be
  trusted with those host privileges. Record the basis for that trust.

The grant and enforcement mechanisms remain open until the relevant extension boundary is designed.

## Target local authorization flow

The planned daemon authenticates the local caller and checks authorization for the requested
operation. A failed authentication or missing authorization is denied. Only an authorized request
reaches a provider. Authentication and authorization mechanisms remain open.

```mermaid
flowchart TD
    accTitle: Target authorization flow for local capability requests
    accDescr: The daemon rejects failed authentication and missing authorization. Only an authorized request reaches a provider.
    client["Local client"]
    subgraph daemon ["Daemon trust boundary"]
        authenticate{"Caller authenticated?"}
        authorize{"Operation explicitly authorized?"}
        deny["Deny request"]
        authenticate -->|Yes| authorize
        authenticate -->|No| deny
        authorize -->|No| deny
    end
    provider["Invoke provider"]
    client --> authenticate
    authorize -->|Yes| provider
```
