# Development tool integration

[Roadmap](roadmap.md) · [Approved decisions and in-flight evidence](https://github.com/GProcess/universal-engine/blob/98ab2bb40a40a322f266b140e97985fe4a1dd9ab/development/decisions/122-tool-integration.md)

This contract belongs to the optional Universal Development SDK. It
describes the Task 122 candidate, not an assertion that the currently
published release contains or qualifies these mechanisms. Check the
task closure evidence before using supervised execution in production.

## Trust boundary

The host explicitly supplies the tool's qualified identity, absolute
native executable path, version text, approved native file identity,
SHA-256 and exact size, provenance and permissions. A digest is not
authority. The host authenticates the evidence, decides the requested
effect and establishes a stable trusted namespace, including the loader,
helpers, project scripts and dependency resolution. The profile does
not admit untrusted builds and is not a filesystem or network sandbox.

The immutable request also contains the exact arguments, explicit
environment, working directory, workspace incarnation, finite monotonic
execution deadline, positive process limit, positive cleanup duration
and separate stdout/stderr bounds. No PATH search, shell, implicit
environment, installation or version-probe execution occurs.

## Ownership and servicing

```mermaid
flowchart TD
    A["Owned SToolRequest"] --> B["PreparedTool::Prepare"]
    B --> C{"Concrete admission"}
    C -->|Refused| D["No creation"]
    C -->|Accepted| E["ToolRecovery::Start"]
    E --> F{"Resources and fresh admission"}
    F -->|Refused| D
    F -->|Created| G["Exclusive ToolOperation"]
    G --> H["Poll / WaitUntil / RequestStop"]
    H --> I{"Root, tree, streams, status resolved?"}
    I -->|Yes| J["Collect owned result"]
    I -->|No| H
    G -->|Abandoned unfinished| K["Host recovery slot"]
    K --> L["Recover exclusive lease"]
    L --> H
```

Include `<ue/development/Tool.hpp>` and link `ue::development`.
The SDK remains independent of Toolkit and of mandatory core product
configuration. On Linux the optional Development library uses the
approved exact OpenSSL Crypto dependency; Windows uses CNG.

| Type or member | Contract |
|---|---|
| `SToolRequest` | Owned request; validated at preparation and fresh admission. |
| `SToolPolicy` | Trusted host callbacks; missing trust, environment or authority refuses admission. |
| `PreparedTool::Prepare` | Verifies concrete workspace and executable evidence; returns a move-only preparation. |
| `ToolRecovery::Start` | Consumes the preparation, reserves recovery before creation and returns the exclusive operation after creation, including postcreation failure. |
| `ToolOperation::Snapshot` | Redacted last observed progress, not a fresh native query. |
| `ToolOperation::Poll` | Services the operation with bounded per-poll work and returns updated progress. |
| `ToolOperation::WaitUntil` | Finite monotonic wait; distinguishes readiness, wait timeout and exhausted cleanup budget. |
| `ToolOperation::RequestStop` | Requests stop; acceptance does not prove native termination. |
| `ToolOperation::Collect` | Requires resolved native obligations; returns owned result once, preserving the lease if allocation fails. |
| `ToolRecovery::Recover` | Reacquires an abandoned unfinished operation for explicit servicing and collection. |

The initial recovery owner has one slot; concurrent owners require
distinct exclusive native resources. The owner is stationary and must
outlive every lease and every unfinished recovery obligation. The host
externally serializes access and services live and abandoned operations
until settled. An unresolved owner lifetime violation is fatal, not an
autonomous crash cleanup guarantee. A host that stops servicing live
operations cannot assume execution deadlines are enforced autonomously.
Kernel calls are not guaranteed to return within a hard real-time bound.

## Native supervision

| Platform | Required profile |
|---|---|
| Windows | Private unnamed Job Object; positive active-process limit; kill on last handle close; no breakaway; atomic assignment and suspended creation before membership verification. Explicit inherited standard handles. Host prevents unrelated inheritable-handle creation races and access to private job handles. |
| Linux | Explicitly pre-provisioned exclusive cgroup v2 domain leaf and matching identity and finite task limit; clone3 directly in the group with pidfd ownership and a private gate before exec. The host must independently establish prevention of migration, external entrants and controller mutation. No elevation, reconfiguration, late assignment or weaker fallback. |

Linux pids.max counts tasks including threads. The attestation callback
does not by itself prove the required isolation. Missing prerequisites
must refuse launch. Positive Linux supervision and migration-prevention
evidence and Windows native qualification remain separate required gates.
Neither backend provides the isolation of an untrusted-code sandbox.

## Results and limits

The initial text limit is 16,384 combined bytes, including separators,
with at most 128 arguments and 128 environment entries. Native limits
also apply. Empty arguments and environment values are preserved.
Malformed UTF-8, embedded NUL, relative executable/working-directory
paths and environment names duplicated ignoring ASCII case are refused.

Each output stream has its own retained prefix (up to 1 MiB) and
observed-byte budget (up to 16 MiB). Retention may be zero and must
not exceed its budget. Draining continues beyond retention; observed
budget overflow requests tree termination. Ordinary stdin is closed.

`SToolResult` reports exit code or signal, stop cause, launch/stop/
observation errors, possible effects, cleanup expiry and native-status
uncertainty independently of owned stdout and stderr results. A collected
result is not synonymous with successful execution. A stop request or
root exit is not proof of tree emptiness. Wait timeout is not cancellation.
Linux EOF without a setup error is not proof that exec succeeded.

Treat retained output as untrusted bytes available only to the authorized
caller. Do not copy raw output, environment or arguments into logs or
receipts. Truncated or incomplete capture cannot represent a complete
machine-readable result. If collection fails, retain ownership and use
the same operation for a later explicit attempt; never silently retry a
launch with uncertain effects.
