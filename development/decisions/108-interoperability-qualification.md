# Task 108 — Integrated interoperability qualification

The maintainer selected [IQ-108-01 A](https://github.com/GProcess/universal-engine/pull/148#issuecomment-8216313645)
on 2026-12-30 under [M10-P06](m10-task-plan.md). Qualify **1.2.0** with an
empty release suffix. Keep the [published v1.1.0](https://github.com/GProcess/universal-engine/releases/tag/v1.1.0)
Runtime as the pinned migration fixture. No tag or publication is authorized.

## Compatibility and deployment

[Task 107 closed](https://github.com/GProcess/universal-engine/pull/148#issuecomment-8216313312)
at `03ef38d1e3fe552c3d23736e3a7b15bc4467d05f`, tree
`7c7636a24373d38fe1cd0e907ae898fd445ab836`. The [comparison with v1.1.0](https://github.com/GProcess/universal-engine/compare/4089695375d695c07913550420748caef8cc89a4...03ef38d1e3fe552c3d23736e3a7b15bc4467d05f)
shows 76 added and 34 modified files. All existing paths retained their
file modes and none were removed. All 98 public headers retained their Git blob identities. The core
sources, existing SDK consumers and standalone CLI entry point are unchanged.
The optional host adds explicitly selected bounded routes, saved plans
and outcome schema 3 alongside existing scalar behavior. The [minor version
rule](../VERSIONING.md) applies. Keep contract, C ABI, wire and schema
versions independent. [Rebuild SDK consumers](../../docs/sdk-integration.md#version-and-abi-stability)
with matching libraries and headers. This review establishes no general
C++ binary compatibility guarantee.

The separate [Applications prefix](../../examples/interop/Installed.md)
requires administrator approval of its location, contents and dependencies.
Only the embedded guest has Wasm isolation. Both trusted processes run
with the caller's authority. The installed examples share the grouping
contribution and preserve separate input identities.

```mermaid
flowchart TD
    A["Measurements in milliseconds"] --> C["Native validation and explicit UTF-8 conversion"]
    B["Severity and message"] --> C
    C --> D["Rust parser in a separate process"]
    D --> E["Shared sample.group guest in the worker"]
    E --> F["Check typed output and cleanup"]
    F --> G["Compare with independent expected bytes"]
```

## Evidence required on the candidate

Use the [approved observations](../../docs/roadmap.md#1832-exit-criteria-and-evidence)
and record actual results in the Task 108 PR. Historical evidence defines
the baseline. It cannot identify new build outputs.

| M10 | Required check |
| --- | --- |
| E01 | Reconcile the [preflight](099-interoperability-preflight.md) and [resource review](106-security-resources.md) with the actual dependencies and trust boundaries. |
| E02 | Exercise [bounded values](100-bounded-data-contracts.md), byte fidelity, invalid UTF-8, record limits, ownership and version rejection. |
| E03 | Verify [explicit adapters](101-explicit-adapters.md), reversible round trips and refusal of ambiguous or unauthorized conversions before dispatch. |
| E04 | Run the [native and external exchanges](102-bounded-exchange.md) with independent C and Rust producers. Check framing, truncation and peer failure. |
| E05 | Execute the [pinned guest](103-optional-wasm.md). Check denied imports, exhaustion, traps, revocation and cleanup without fallback. |
| E06 | Reload the [mixed plan](104-host-composition.md) and run native, external and Wasm routes from the installed deployment. |
| E07 | Compare [both examples](105-representative-applications.md) against the [independent observer](../../tests/interop/applications.py). Check the shared guest identity. |
| E08 | Check denied effects against a live observation control, redaction, cancellation, child loss, uncertainty, teardown and subsequent success. |
| E09 | Exercise the CLI, scalar plans, SDK and C ABI consumers, exact version refusal, legacy protocols and optional builds. |
| E10 | Compare equal-work timings and separate allocation controls, CPU, peak memory, copies, startup, idle behavior and installed footprint. Report hosted sampling limits. |
| E11 | On GCC Linux and MSVC Windows x64, verify [relocation](107-installation-migration.md), six companion refusals, offline execution and [rollback](../../cmake/CheckApplicationsUpgrade.cmake) with the previous prefix unchanged. |
| E12 | Bind both phases to exact commits, trees, workflow attempts, receipts, original artifact identifiers, SHA-256 values and independent audits. |

## Closure

Require the full [integration workflow](../WORKFLOW.md#6-integration-state-machine)
before protected integration and again on the resulting main commit. Audit
each phase's own seven original ZIPs, thirteen inner archives and Windows
OpenSSL kit. Verify generated CMake text against references independent of
the candidate archives. Distinguish installed execution on qualified runners
from read-only byte inspection. Record discrepancies and resolve them before
closure. Qualification does not select official assets or change the latest
published version.
