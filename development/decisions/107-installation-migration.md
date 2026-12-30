# Task 107 — Installation and migration

The maintainer approved [IM-107-01 A](https://github.com/GProcess/universal-engine/pull/147#issuecomment-8203584816)
on 2026-12-30. [Alternatives and tradeoffs](https://github.com/GProcess/universal-engine/pull/147#issuecomment-8202891857)
and [106 evidence](https://github.com/GProcess/universal-engine/pull/147#issuecomment-8202869493)
establish the baseline. Retain 1.1.0 pending a separate decision.

## Deployment

The optional [Applications package](../../examples/interop/Installed.md)
has its own x64 GCC Linux or MSVC Windows prefix. Ordinary Runtime, SDK,
Complete and library-only inventories remain unchanged. No service,
installer, update client, package manager or global registration.
The administrator verifies the trusted archive and authorizes the exact
prefix and loader dependencies, protecting them through cleanup.
No approval travels inside the archive. There is no filesystem sandbox
for trusted code or guarantee against concurrent privileged replacement.

```mermaid
flowchart TD
    A["Verify archive and approve protected prefix"] --> B["Relocated application host"]
    B --> C["Resolve actual image and fixed companions"]
    C --> D["Check parser and worker against compiled hashes"]
    D --> E["Admit one complete plan"]
    E --> F["Parser process"]
    F --> G["Worker with pinned guest"]
    G --> H["Cleanup and final authorization"]
```

The [installed host](../../examples/interop/Deployment.cpp) has a separate
build role. An empty generated header fails closed. Only the explicit
[packaging command](../../cmake/PackageApplications.cmake) supplies the
three reviewed identities after verifying the private stage. The runtime
uses no adjacent pin file. Rebuild and reapprove the whole unit when a
companion changes. Preserve all [105](105-representative-applications.md)
plan, launch and transfer checks. DLL and shared-library resolution by the
OS precedes application checks and requires a trusted loader configuration.

## Inventory and evidence

The [builder](../../tests/interop/package.py) uses the frozen graph and
verified components from [103](103-optional-wasm.md). Workspace license
texts for [Wasmi](https://github.com/wasmi-labs/wasmi/tree/73043945031ca07ab283bcad9d0d45c0c01cb4c7)
and [wasmparser](https://github.com/bytecodealliance/wasm-tools/tree/e66235859a6ec0502bf6f9dcc358953eda4cafcc)
follow the exact crate source revisions, with trailing whitespace normalized.
The libm 0.2.16 source notice file groups identical comment blocks by path.
Preserve the active crate texts, Rust standard library copyright inventory,
Cargo third-party notices and host JSON license. Check actual native imports
on both systems. Reassess notices and pins on any dependency change.

- Package and extract a fresh archive. Relocate it, restrict the runtime
  search path, refuse missing, swapped and altered children despite a
  complete working-directory decoy, then compare both outputs byte for byte
  with the Python observer. The observer is external to the deployment.
- [Explicit migration fixture](../../cmake/CheckApplicationsUpgrade.cmake)
  fetches only the pinned published v1.1.0 Runtime for each target in CI.
  Verify its revision and executable. Select a fresh candidate Runtime and
  independent Applications prefix. Move both aside, reselect the previous
  executable and compare the entire retained prefix. This is a revision
  transition at the same product version. v1.1.0 had no Applications package.
- Keep the existing independent installed SDK and optional-build matrix.
  Audit both original CI artifacts with the [independent verifier](../../.github/scripts/audit_applications.py)
  in addition to the five ordinary provider archives. Supply the verified
  Git revision, compiler, original ZIP bytes and provider SHA-256, parser,
  worker and guest hashes and guest size from the corresponding Release
  log. Check exact sources, toolchain notices, pins, embedded guest,
  inventory, checksums and metadata without running downloaded code.

Task 108 still requires one integrated candidate. Qualification artifacts
do not authorize publication or change the official asset set.
