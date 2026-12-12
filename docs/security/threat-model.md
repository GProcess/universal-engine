# Initial threat model

The bootstrap exposes local CLI help and version commands. PR #6 integrated the native C++ System
Provider. PR #7 integrated a local lifecycle library for trusted C++ callers.
The daemon, IPC, extension loading, network listeners, and credential storage are planned.
This model guides the design of those subsystems and must
evolve with their trust boundaries.

## Assets and trust boundaries

Protect credentials, personal data, configuration, command execution, engine and extension
integrity, and availability. Treat remote peers, external applications, imported data, and
third-party extensions as potentially untrusted. Document the identity, permissions, and data
that cross each boundary.

The main planned boundaries are the caller and local endpoint, dispatch into providers and runtime
controls, optional privileged helpers, extension isolation, and component and update delivery.
Remote peers add a separate boundary when distributed networking is introduced.

The [native System Provider](../architecture/system-provider.md#trust-boundary) runs with the
trusted caller's existing permissions. It validates and bounds OS-supplied data and can return a
local hostname that requires controlled disclosure. Runtime authorization must precede activation
and every effect of an invocation.

[DD004](../architecture/runtime.md#lifecycle-and-ownership) runs caller-supplied code in process.
Ownership grants no user or runtime permission. The host must trust each component, authorize its
effects and restrict copies of diagnostics, which may contain native details. The factory checks
composition and budget and reserves bookkeeping proportional to the entry count. Hosts must bound
that count and diagnostic text. A blocking callback or hook can prevent progress. Deadlines cannot
force quiescence. Stop concurrent access before destruction and terminate on uncertain integrity.

[DD005](../architecture/registry.md) adds a trusted in-process dispatch boundary. A malicious
request can probe for hidden siblings, race revocation or stop, exhaust slots or extract native
details from partial reports. Require complete scope visibility before abbreviated resolution,
check exact visibility before reporting saturation, filter aggregate references and errors,
and reauthorize after waiting and activation. Bound host inputs and caller concurrency outside
the registry too. Timing and shared load can still be observable. Trusted C++ providers and
policies can bypass process-local checks. Never expose registry diagnostics or a caller object
as user-controlled input. A compromised process requires containment outside this boundary.

## Security requirements

The [security architecture](architecture.md) specifies the planned controls. In particular,
the [invocation sequence](architecture.md#authorization-and-discovery) shows where failed identity
or authorization checks end a request. Validate the applicable controls and abuse cases before a
subsystem exposes a new trust boundary.

## Extension permissions and trust

Evaluate permission declarations, authorization decisions, isolation, and trust assumptions
separately. A native extension admitted in process can use the host process's privileges. Assess
its actual access and review the basis for trusting it. Follow the
[extension requirements](architecture.md#extension-trust-secrets-and-audit) for grants,
containment, and diagnostics.

## Trust limits

Local authentication relies on trustworthy OS-supplied identity and ownership of the local
endpoint. Different applications running as the same OS user can share that identity. The
initial model cannot distinguish all such callers or protect against an attacker who controls
an authorized user's processes. Stronger application identity would need a separate design.

Protections depend on a trustworthy OS and platform. Compromised administrators and kernels can
undermine OS policy and isolation. A compromised hardware trust root can undermine assurances
that depend on it. Document what any integrity or attestation mechanism assumes and what its
verification establishes before making protection claims.

## Verification priorities

| Threat | Planned evidence |
| --- | --- |
| Endpoint impersonation, unauthorized invocation, or replay | Verify endpoint ownership for each native transport. Test denied, uncertain, and inappropriate repeated requests. Check that authorization failures never reach providers or runtime controls. |
| Privilege escalation and malicious extensions | Test independent helper caller authentication and authorization, including requests from the daemon. Verify independent uninstallation where feasible. Test aggregate effects, grants, and isolation where introduced. |
| Path traversal, invalid inputs, and resource exhaustion | Test trust boundary validation, documented data and workload limits, and overload behavior. |
| Credential or capability information disclosure | Review discovery filtering and diagnostic redaction. Verify security audit events remain active at every ordinary logging threshold. |
| Dependency, component, or update compromise | Review provenance and integrity policies and test rejection or isolation on verification failure as those controls are introduced. |

These are verification priorities for planned components. Record the platform, version, tests,
and limitations before claiming a protection has been verified.
