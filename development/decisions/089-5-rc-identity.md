# Task 089.5 — Prerelease identity (RC-0895-01)

Status: approved design; implementation and full qualification pending.

Maintainer approval, 2026-12-25:
[explicit approval receipt](https://github.com/GProcess/universal-engine/pull/118#issuecomment-8070377774).
The [089.1–089.4 closure](https://github.com/GProcess/universal-engine/pull/118#issuecomment-8070361559)
is complete. Base `0f6c3180476bf9e3d3d090f0f656b2a435ff6740`, tree
`745932d35efa3298f7f7605a1fd7a85a221f8c1b`.
The [approved M08 plan](m08-task-plan.md) remains authoritative.
Approval permits construction and qualification, not a tag or publication.

## Approved contract and implementation decisions

- Numeric CMake project version 1.0.0; the existing SVersion aggregate
  and noexcept GetVersion() preserve their types, layout and semantics.
- Explicit non-cache, source-controlled UE_RELEASE_SUFFIX: rc.1 for this
  candidate, empty for stable. The bounded supported suffix grammar is
  rc.N with positive decimal N and no leading zero. Derive the complete
  release identity once, without environment or time inputs.
- Add nodiscard noexcept GetVersionString() returning std::string_view
  over immutable static storage in the linked core; allocation-free,
  no caller-owned buffer, synchronization or platform dependency.
  Do not reinterpret ABI/protocol/schema identities.
- CLI no-argument/version output, SDK consumer output, profile names,
  build-info version and original artifact manifest use 1.0.0-rc.1.
  Preserve the 14 metadata keys and configure-time snapshot semantics.
- Preserve CMake numeric ExactVersion and generated architecture check.
  In the version file, reject a mismatching complete identity before
  numeric/architecture checks; an omitted identity rejects a prerelease.
  The package config checks again before importing any target (including
  unversioned discovery). Consumers explicitly set
  UniversalEngine_REQUIRED_RELEASE_VERSION and request the exact numeric
  version via find_package. The installed config reports
  UniversalEngine_RELEASE_VERSION. Stable numeric-only callers retain
  their existing selection behavior; stable packages reject a different
  explicit identity. No new installed file, dependency or native ABI.
- The existing guide and example use a full UE_REQUIRED_VERSION input,
  derive the numeric selector, and print the linked complete identity.
  Keep exact-version and exact package location checks.
- Allow only numeric or the explicit rc.N suffix in stage identity and
  archive names, derive full identity from exact source in the audit
  manifest, retain stable fixtures and repeat them for the RC.
  The exact-tree reuse classifier rejects suffix transitions even when
  numeric version is unchanged. Update the reviewed SDK snippet consumer
  identity in the existing impact classifier; its other restrictions stay.

## Qualification plan

Full version-transition PR and main matrices under the active workflow,
not a documentation or exact-tree equivalence shortcut. Run existing
all-platform and optional configuration coverage, sanitizers, resource
and benchmark controls, quality assurance and distribution gates.
Check both version API results and compile-time return/noexcept contracts;
actual Runtime identity/CLI and clean independently extracted SDK.
Retain existing wrong numeric version refusal; add same-numeric wrong
identity refusal (stable and other RC), direct legacy numeric and
unversioned candidate refusal before target import. Check stable
counterpart refusal of an explicitly requested RC. Exercise malformed
suffix and stage-manifest controls and the existing release-transition
guard for RC-to-RC and RC-to-stable. Verify exact source and independently
audit original outer hashes and all eleven inner profiles including
library-only distributions in both required phases. Reconcile every
Q-01–30, O01–40 and additional mandatory scenario with actual candidate
results and remaining findings. Do not equate historical evidence or
successful compilation with V1 acceptance.

The latest published release remains v0.6.0. The future candidate tag
v1.0.0-rc.1 is not created by this decision. Release notes and actual
asset manifest follow qualification; publication remains separate.
