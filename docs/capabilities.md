# Capability catalog

## Current capabilities

| Capability | Status | Available interface | CTest coverage |
| --- | --- | --- | --- |
| Display usage | Implemented | CLI `--help` or invocation without arguments | `cli_help`, `cli_no_args` |
| Report the engine version | Implemented | CLI `--version` and C++ `universal::version()` | `cli_version`, `core` |

PR #7 integrated the [DD004 lifecycle](architecture/runtime.md#lifecycle-and-ownership)
in Task 011. Trusted C++ hosts can drive their own components through
`Universal::Runtime`. The tests are `runtime_lifecycle`, `runtime_concurrency`, `runtime_deadline`,
and `runtime_allocation`. This interface exposes no public shutdown capability or discovery.

GitHub Actions runs [3](https://github.com/GProcess/universal-engine/actions/runs/48867607907) and
[4](https://github.com/GProcess/universal-engine/actions/runs/48868484250) passed all five bootstrap
tests, including `cli_invalid`, in Debug and Release on both `windows-latest` and `ubuntu-latest`.
[Post-merge CI for PR #2](https://github.com/GProcess/universal-engine/actions/runs/48889190756)
also succeeded on all four combinations at commit `7ca1763624c3e6dfe74f16b27821292aed35d785`.
This evidence applies to the bootstrap. See the [platform matrix](architecture/platforms.md#support-and-validation)
for planned targets and current verification scope.

## Planned foundation capabilities

The six system identifiers are approved for [v0.1.0](releases/v0.1.0.md). The portable
[System Provider contract](architecture/system-provider.md) and simulated-provider tests were
integrated in PR #5. PR #6 integrated the native C++ interface for Windows x64 and Linux x64.
See the [platform matrix](architecture/platforms.md#support-and-validation)
and [native verification scope](architecture/system-provider.md#verification-scope). Task 012 adds
[in-process discovery and dispatch](architecture/registry.md) locally, pending review.
All six contracts are version 0.1.0. The optional lazy `system.native/default` requires
explicit host authorization for each requested read and every aggregate member. Reads run
with process privileges and can reveal host details. IPC and CLI access remain planned. The two
runtime control identifiers remain proposed.

| Identifier | Operation | Responsible component | Status |
| --- | --- | --- | --- |
| `system.os.read` | Read OS name, version, and architecture | System Provider | Native PR #6, registry pending review |
| `system.cpu.read` | Read static CPU information | System Provider | Native PR #6, registry pending review |
| `system.memory.read` | Read total and available physical memory | System Provider | Native PR #6, registry pending review |
| `system.uptime.read` | Read system uptime | System Provider | Native PR #6, registry pending review |
| `system.hostname.read` | Read the hostname | System Provider | Native PR #6, registry pending review |
| `system.info.read` | Read aggregated system information | System Provider | Native PR #6, registry pending review |
| `runtime.logging.level.set` | Temporarily change the logging level | Runtime | Planned |
| `runtime.shutdown` | Request graceful daemon shutdown | Runtime | Planned |

See the [capability and resource model](architecture/core-contracts.md#capabilities-and-resources)
for the relationship between this catalog and runtime discovery.

## Domain taxonomy

Use the [Universal Capability Atlas](vision/capability-atlas.md) for prospective domains and
integration opportunities. This catalog records concrete contracts, status, and verified support.
The local registry reports capabilities available from a running instance, subject to
availability and authorization.

## Status and expansion policy

- **Implemented.** The capability works, is documented, and has relevant tests for the declared
  provider and platform scope.
- **Planned.** The capability has a defined direction and is unavailable for use.
- **Experimental.** An implementation is available for evaluation, with documented limitations
  and stability expectations.
- **Unsupported.** The capability is unavailable in the stated scope. Record the known reason
  and any applicable platform or provider limits.

Add entries when there is a concrete implementation, plan, or support decision to document.
Describe each capability's contract, available providers, required permissions, lifecycle status,
and tested platform coverage. Record relevant software, protocol, hardware, and licensing limits.
Allow multiple providers for the same contract where useful and record status per provider or
platform wherever it varies. Prefer an adapter when existing software can fulfill the contract.

A future machine-readable form of this catalog should capture capability identifiers, input and
output schemas, and the same provider, compatibility, permission, and status information.
