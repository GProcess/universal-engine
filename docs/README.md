# Universal Engine documentation

**Engine 0.0.1 · source checkout**. Start with the [first build](guides/start.md).
The CLI prints help and version. Trusted C++ applications can also run components and
authorize provider calls. No release is maintained. [v0.1.0](releases/v0.1.0.md) describes
a future foreground product. [Terms and version numbers](glossary.md) explain the distinction.

## Choose a path

| Goal | Start here | Check the result |
| --- | --- | --- |
| Learn the CLI or try a clean build | [Windows and Linux tutorial](guides/start.md) | [CLI implementation](../apps/cli/main.cpp) and [usage test](../tests/check_cli_usage.cmake) |
| Embed the libraries or implement a provider | [Run a controlled host](guides/host.md) | [Typed contracts](architecture/registry.md#contracts-and-composition) and [tests](../tests/registry/composition.cpp) |
| Select capabilities or evaluate a platform | [Catalog](capabilities.md) and [platform matrix](architecture/platforms.md#support-and-validation) | [Native limits](architecture/system-provider.md#native-sources-and-bounds) |
| Operate, diagnose or remove a build | [Recovery guide](guides/troubleshooting.md) | [Report a problem](guides/troubleshooting.md#report-a-problem) |
| Assess enterprise security or deployment | [Threat model](security/threat-model.md) and [planned security](security/architecture.md) | [Release gates](releases/v0.1.0.md#release-readiness) and [policy](../SECURITY.md) |
| Review architecture or contribute | [Architecture](architecture/overview.md), [design records](design/README.md), [roadmap](../ROADMAP.md) | [Evidence](evidence/README.md) and [contribution workflow](../CONTRIBUTING.md) |
| Trace an ID, change or failing test with local tools | [Index and commands](metadata/README.md) | [Validation tests](../tools/docs/test_validate.py) and [agent workflow](../AGENTS.md) |

## Find a subsystem

Follow [errors](architecture/core-contracts.md#errors-and-diagnostics),
[system reads](architecture/system-provider.md), [runtime](architecture/runtime.md) or
[dispatch](architecture/registry.md) for requirements. Use the
[design map](design/README.md) to reach declarations, source, named tests and revisions.
For planned work consult [IPC](architecture/ipc.md), [extensions](architecture/extensions.md),
[performance goals](architecture/performance.md), [subsystem tracks](vision/subsystems.md)
and [unresolved questions](architecture/overview.md#open-design-questions).

The Atlas suggests domains. Only reviewed entries reach the catalog. A host selects contracts
and providers, then filters live results for each caller. Discovery grants no access.

```mermaid
flowchart TD
    accTitle: From proposed domain to visible binding
    accDescr: Review selects catalog entries from potential domains. Host composition selects bindings. Policy filters discovery and checks calls separately.
    A[Atlas] -->|review| B[Catalog]
    B -->|host selection| C[Fixed registry]
    C -->|visibility| D[Caller view]
    C -->|per-call authorization| E[Typed operation]
```
