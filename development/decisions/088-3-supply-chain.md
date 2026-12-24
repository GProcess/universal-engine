# Task 088.3 — Supply chain and security maintenance

[Approved M08 plan](m08-task-plan.md) · [Inventory](088-1-distribution-inventory.md) ·
[Installation evidence](088-2-installation-compatibility.md) ·
[Policy](../../SECURITY.md)

## Decisions and ownership

The maintainer approved private GitHub vulnerability reporting, review
of the latest stable release and main, and coordinated disclosure
without guaranteed deadlines or backports. Verify private intake on
the [advisories page](https://github.com/GProcess/universal-engine/security/advisories)
before marking this gate complete. Never submit a test report or
expose sensitive details in public. The maintainer owns triage,
dependency review, validation and release decisions. See
[GitHub configuration](https://docs.github.com/en/code-security/how-tos/report-and-fix-vulnerabilities/configure-vulnerability-reporting/configure-for-a-repository).

## Scoped software bill of materials

[SPDX 2.3 JSON](088-3-550e48a85102.spdx.json) covers the exact eleven
archives of [main 550e48a85102](https://github.com/GProcess/universal-engine/pull/91#issuecomment-8047205781).
The five original provider archives distinguish identically named
normal and library-only SDKs. The SBOM describes the inner archives,
their SHA-256 values, source commit, direct executable imports,
optional consumer OpenSSL versions, observed compiler and CMake
versions, and the two external workflow actions. The [full component
map](082-architecture-minimality-audit.md) covers platform-specific
headers, Threads, loader, IPC and isolation facilities.

This package-level inventory has 36 package records and 79 relationships.
Files were inventoried separately in 088.1. No file-level license
conclusion, downstream runtime patch level or transitive host SBOM
is asserted. Keep the historical revision immutable. Generate the
corresponding SBOM from the exact RC and final builds before release.
Do not promote this qualification snapshot to a release manifest.

Reconcile each archive with its artifact ID, role, original digest,
profile and compiler. Verify uniqueness of SPDX identifiers, resolution
of relationship endpoints and each archive digest against the receipt.
Validate with the [SPDX 2.3 JSON schema](https://github.com/spdx/spdx-spec/blob/v2.3/schemas/spdx-schema.json)
at blob `ee61e6686e885f8139c132647fd0b4f483b8fb81`. The SPDX data
license applies to the inventory. It does not relicense product files.

## License and notice review

| Boundary | Evidence and disposition |
| --- | --- |
| Universal Engine | All 11 archives contain the repository [Apache-2.0 license](../../LICENSE). No separate repository NOTICE file or packaged third-party runtime payload was identified. Preserve the license and reassess notices when adding third-party material. |
| OpenSSL | [OpenSSL 3.x](https://openssl-library.org/source/license/) uses Apache-2.0. SDK examples can link the consumer's installation. No OpenSSL library ships in the inspected archives. Review notices and provider terms before bundling any copy. |
| Linux toolchains | [GCC runtime exception](https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html) and [LLVM terms](https://llvm.org/docs/DeveloperPolicy.html) concern different components. Both Linux executables import libstdc++ and libgcc_s from the host. Record actual target libraries separately from compiler identity. |
| Windows | The executable imports MSVC, Universal CRT and OS facilities. No redistributable installer is included. Check the [Microsoft redistribution terms](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files) before changing that boundary. |
| Build and CI | [CMake](https://cmake.org/licensing/) uses BSD-3-Clause. Four generated CMake files ship with each SDK. The CMake program and Actions do not ship. [Checkout](https://github.com/actions/checkout/blob/3d3c42e5aac5ba805825da76410c181273ba90b1/LICENSE) and [artifact upload](https://github.com/actions/upload-artifact/blob/cf430e030ddbb5b0abf93d22962f4752f3646cd9/LICENSE) both carry MIT licenses at the pinned revisions. |

These observations apply to the inspected composition. They do not
establish blanket legal clearance for downstream redistribution.

## Dependency and advisory dispositions

- Ubuntu 24.04 x64. The [baseline image](https://github.com/actions/runner-images/blob/ubuntu24/20261129.29/images/ubuntu/Ubuntu2404-Readme.md)
  lists OpenSSL and libssl-dev 3.0.13-0ubuntu3.16. Historical logs
  identify upstream 3.0.13 only. The installed Ubuntu revision cannot
  be established retroactively from pkg-config.
  [USN-9466-1](https://ubuntu.com/security/notices/USN-9466-1)
  specifies 3.0.13-0ubuntu3.18 for libssl-dev, libssl3t64 and openssl.
  Treat the older environment as unresolved for this notice. Require
  a fresh hosted observation of all three packages at or above the
  fixed Ubuntu revision. This threshold is specific to Noble CI.
- Windows x64. The [baseline image](https://github.com/actions/runner-images/blob/win25-vs2026/20261213.340/images/windows/Windows2025-VS2026-Readme.md)
  and the original CLI and library output identify 3.6.5.
  [Upstream 3.6 release notes](https://openssl-library.org/news/openssl-3.6-notes/)
  identify it as a security update. An Ubuntu package revision
  comparison does not apply here. Review current upstream and provider
  advisories at each candidate. Listed DLL hashes identify available
  files and do not by themselves prove runtime selection.
- Exposure. The standalone command does not directly import OpenSSL.
  The Linux native loader consumes Crypto independently of optional
  TLS. Remote interaction consumes SSL and Crypto on both systems.
  Recheck both profiles on provider changes. Do not infer that every
  advisory applies to every consumer or that unbundled code has no risk.
- Toolchain and CI. The observed images list Ninja 1.13.2. The two
  external action pins are in the SBOM. [Dependabot](../../.github/dependabot.yml)
  checks GitHub Actions weekly. The maintainer separately reviews
  compiler, OS, OpenSSL and runtime notices and records affected
  profiles, remediation, limitations and evidence before publication.

## Qualification contract

[OpenSSL setup](../../.github/scripts/setup_openssl.ps1) records
the existing version checks and Windows runtime candidates. On hosted
Ubuntu runners the [package helper](../../.github/scripts/install_ubuntu_packages.sh)
reports package revisions and uses dpkg version ordering. Current
OpenSSL installations need no download. Older installations use the
same signed Ubuntu archive, fallback and time bounds as
[Clang preparation](../../.github/scripts/setup_clang.sh).
Only the selected package group is requested. Refuse package removal,
failed verification or a still-stale revision. No product dependency,
machine-wide source configuration or release policy changes.

Require full native and assurance qualification on both phases,
including actual hosted package logs and independent original archive
audits. Record availability of confidential intake separately. G08
also requires 088.4 provenance and reproducibility. Preserve all
088.1 findings and the final documentation and release gates.
