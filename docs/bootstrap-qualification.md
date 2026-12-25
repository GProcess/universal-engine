# Bootstrap Qualification

> **Historical context:** This record documents M00 at its original qualification stage.
> Version statements, results and limitations below describe that historical stage, not the current release.
> For current status, see the [roadmap](roadmap.md).

## 1. Purpose

This document records the qualification of Milestone 00 — Bootstrap.

It establishes the initial development, build, testing, security and
technical baseline of Universal Engine.

The qualification covers the initial project infrastructure and
implementation. It does not constitute qualification of the complete
Universal Engine architecture or version 1.0.0.

## 2. Qualification Reference

| Property | Value |
| --- | --- |
| Qualification date | 2026-12-16 |
| Milestone | 00 — Bootstrap |
| Project version | 0.0.1 |
| Repository | GProcess/universal-engine |
| Reference commit | ef447b98654fefd2726d0f3c1252040fbdab4764 |
| License | Apache-2.0 |
| Primary implementation language | C++23 |
| External engine dependencies | None |
| Qualification result | Passed within the defined scope |

The reference commit identifies the implementation evaluated by the
qualification procedures.

The qualification report itself is introduced after that reference
commit.

## 3. Bootstrap Tasks

| Task | Responsibility | Result |
| --- | --- | --- |
| 001 | Legacy Repository Preflight | Passed |
| 002 | Legacy Repository Archiving | Passed |
| 003 | New Repository Creation | Passed |
| 004 | Toolchain Qualification | Passed within scope |
| 005 | Project Foundations | Passed |
| 006 | Coding Standards | Passed |
| 007 | Build System | Passed |
| 008 | First C++ Implementation | Passed |
| 009 | Testing and CI | Passed |
| 010 | Bootstrap Qualification | Passed within scope |

Milestone closure requires publication of this report.

## 4. Repository

The previous implementation is preserved in the archived
`GProcess/universal-engine-legacy` repository.

The new implementation uses a clean development history.

The following repository properties have been established:

- Public repository.
- Apache License, Version 2.0.
- Protected main branch.
- Pull request-based integration.
- Required continuous integration checks.
- Linear commit history.
- Disabled force pushes and branch deletion on main.
- Automatic cleanup of merged development branches.
- Local configurations excluded from version control.

Git repository integrity was verified using `git fsck --full`.

Local and remote reference commits were identical during qualification.

The working tree remained clean after the qualification procedures.

## 5. Foundation Decisions

All 81 approved foundation decisions are recorded in
`foundation-decisions.md`.

| Round | Subject | Decisions |
| --- | --- | ---: |
| 01 | Universal Vision | 8 |
| 02 | Universal Coverage | 10 |
| 03 | Fundamental Primitives | 13 |
| 04 | Extension Architecture | 14 |
| 05 | Minimal Core | 10 |
| 06 | Architecture and Contracts | 14 |
| 07 | Repository and Development Environment | 12 |
| | Total | 81 |

The decision inventory, identifiers and ordering were verified.

The decisions establish architectural requirements and directions.
Their presence does not imply implementation or validation of all
corresponding mechanisms.

## 6. Development Environment

### 6.1. Windows

| Component | Version |
| --- | --- |
| Operating system | Windows 11 |
| Architecture | x86-64 |
| PowerShell | 7.6.11 |
| Git | 2.53.0.windows.1 |
| MSVC | 19.51.36260 |
| Windows SDK | 10.0.26100.0 |
| CMake | 4.2.3 |
| Ninja | 1.13.2 |
| clang-format | 19.1.7 |
| clangd | 22.1.3 |
| Editor | Zed |

### 6.2. Linux

| Component | Version |
| --- | --- |
| Operating system | Fedora 44 under WSL2 |
| Architecture | x86-64 |
| GCC | 16.2.1 |
| Clang | 22.1.8 |
| CMake | 4.3.0 |
| Ninja | 1.13.2 |
| Git | 2.56.0 |
| clang-format | 22.1.8 |

### 6.3. Local Configuration

Windows and Linux use a common source repository.

Windows build files are generated on the Windows filesystem.

Linux build files are generated on the native Linux filesystem.

Generating Linux build files directly on the mounted Windows
filesystem caused permission-related CMake configuration failures.

Moving the generated build files to the native ext4 filesystem
resolved the observed failures.

Machine-specific CMake presets remain excluded from version control.

The local clangd configuration references the generated compilation
database and remains excluded from the repository.

## 7. Coding Standards

The canonical coding standards are recorded in `coding-standards.md`.

The project establishes its own naming conventions, selective semantic
type prefixes and formatting rules.

The reference formatter is clang-format 19.1.7.

The common formatter configuration was accepted by clang-format
19.1.7 and 22.1.8.

Both versions produced identical output for the representative
formatting sample.

All project-owned C and C++ source files passed reference formatter
validation.

Identical formatting behavior for every possible source construct
across different formatter versions is not guaranteed.

## 8. Build System

The project uses CMake and Ninja.

The build configuration provides:

- C++23 compilation requirements.
- Debug and Release configurations.
- Out-of-source builds.
- Shared configuration presets.
- Optional machine-specific presets.
- Compilation database generation.
- Target-specific compiler diagnostics.
- Configurable warnings as errors.
- Optional test infrastructure.
- No mandatory third-party library dependencies.

### 8.1. Local Build Matrix

| Compiler | Debug | Release |
| --- | --- | --- |
| Windows MSVC | Passed | Passed |
| Linux GCC | Passed | Passed |
| Linux Clang | Passed | Passed |

All six configurations were independently configured, rebuilt and
tested using dedicated qualification build directories.

Warnings as errors were enabled for project-owned targets.

No compiler warnings or compilation failures were observed.

Compilation databases were generated for all six configurations.

### 8.2. Build Without Tests

| Configuration | Result |
| --- | --- |
| Windows MSVC Release | Passed |
| Linux GCC Release | Passed |

The static library can be built with `BUILD_TESTING=OFF`.

Test infrastructure is not required by the library.

### 8.3. Minimum CMake Version

The declared minimum CMake version is 3.25.

The exact version 3.25.0 was evaluated using official portable
distributions.

The downloaded archives were checked against the published SHA-256
checksums before extraction.

| Compiler | Debug | Release |
| --- | --- | --- |
| Windows MSVC | Passed | Passed |
| Linux GCC | Passed | Passed |
| Linux Clang | Passed | Passed |

All six configurations were successfully generated, compiled, linked
and tested.

The existing CMake installations remained unchanged.

CMake 3.25.0 emitted a developer warning concerning experimental
C++20 module dependency support during Windows configuration.

The project does not currently use C++ modules.

The warning did not prevent successful configuration, compilation,
linking or testing.

No warning suppression was introduced.

Minimum-version compatibility must be preserved or explicitly revised
as the build system evolves.

## 9. Representative Language Qualification

The following language and standard library facilities were evaluated
using a standalone qualification program.

| Facility | Standard | MSVC | GCC | Clang |
| --- | --- | --- | --- | --- |
| std::expected | C++23 | Passed | Passed | Passed |
| std::to_underlying | C++23 | Passed | Passed | Passed |
| if consteval | C++23 | Passed | Passed | Passed |
| Concepts | C++20 | Passed | Passed | Passed |
| std::span | C++20 | Passed | Passed | Passed |
| std::variant | C++17 | Passed | Passed | Passed |
| std::optional | C++17 | Passed | Passed | Passed |

The qualification program compiled and executed successfully with all
three local toolchains.

Compiler warnings were treated as errors.

These checks establish representative feature availability.

They do not constitute exhaustive C++23 language or standard library
conformance testing.

The same feature inventory has not yet been qualified against every
continuous integration compiler.

In particular, compatibility of `std::expected` with the Clang and
standard library combination used by CI must be verified before that
facility becomes a project requirement.

## 10. Initial Implementation

The initial implementation provides a static C++ library.

| Property | Value |
| --- | --- |
| CMake target | ue_core |
| CMake alias | ue::core |
| Public header | include/ue/Version.hpp |
| Implementation | src/Version.cpp |
| Public structure | ue::SVersion |
| Public function | ue::GetVersion() |
| Test source | tests/VersionTests.cpp |
| Test identifier | ue.version |

The version is defined in `CMakeLists.txt` and propagated to the
implementation through private compilation definitions.

Version retrieval returns a value without requiring dynamic allocation
or throwing exceptions.

This implementation establishes the initial public C++ interface and
library integration path.

It does not yet provide the fundamental runtime mechanisms described
by the foundation decisions.

## 11. Initial Binary Size Baseline

Binary sizes were measured after independent local qualification builds.

All values are expressed in bytes.

| Compiler | Configuration | Static library | Test executable |
| --- | --- | ---: | ---: |
| MSVC | Debug | 3656 | 94720 |
| MSVC | Release | 1094 | 20480 |
| GCC | Debug | 6974 | 124464 |
| GCC | Release | 1406 | 17840 |
| Clang | Debug | 6758 | 102504 |
| Clang | Release | 1134 | 18448 |

### 11.1. Measurement Scope

The measured files are:

- `ue_core.lib` on Windows.
- `libue_core.a` on Linux.
- `ue_version_tests.exe` on Windows.
- `ue_version_tests` on Linux.

Separate debugging information, build intermediates, external runtime
libraries and other auxiliary files are not included.

The measurements represent individual file sizes.

They do not establish total distribution size, resident memory
consumption, processor usage or runtime performance.

Binary format, toolchain and debugging information differences prevent
direct conclusions about relative compiler efficiency.

### 11.2. Future Measurements

Additional measurements will be introduced when meaningful runtime
functionality becomes available.

Relevant measurements may include:

- Initialization and shutdown costs.
- Resident and peak memory consumption.
- Dynamic allocations.
- CPU utilization.
- Operation latency.
- Operation throughput.
- Idle resource consumption.
- Distribution size.

Measurements must remain reproducible and comparable within their
defined scope.

## 12. Continuous Integration

Continuous integration is implemented using GitHub Actions.

The initial validation matrix contains eight jobs.

| Job | Pull Request | Main |
| --- | --- | --- |
| Formatting | Passed | Passed |
| Windows / MSVC / debug | Passed | Passed |
| Windows / MSVC / release | Passed | Passed |
| Linux / gcc / debug | Passed | Passed |
| Linux / gcc / release | Passed | Passed |
| Linux / clang / debug | Passed | Passed |
| Linux / clang / release | Passed | Passed |
| Linux / GCC / Without tests | Passed | Passed |

The initial pull request and post-integration workflow executions
completed successfully.

### 12.1. Evidence

- Pull request: https://github.com/GProcess/universal-engine/pull/1
- Initial CI: https://github.com/GProcess/universal-engine/actions/runs/49915970809
- Main CI: https://github.com/GProcess/universal-engine/actions/runs/49917519999

The pull request was integrated using rebase and merge.

The development branch was removed after integration.

The local repository was synchronized with the resulting main commit.

### 12.2. Maintenance

GitHub Actions dependencies are pinned to specific commit identifiers.

Weekly Dependabot version updates are configured.

The initial execution of the Dependabot update schedule remains to
be observed.

Compiler versions provided by CI may differ from local compiler
versions.

Compatibility requirements must be validated as new language and
standard library facilities are introduced.

## 13. Repository Security

The repository owner configured the initial branch protection and
security settings.

The main branch requires pull requests, successful CI checks,
up-to-date branches, resolved conversations and linear history.

Administrator bypass of the configured requirements is disabled.

External pull request approval is not mandatory during individual
development.

Repository security settings were confirmed by the repository owner.

The available GitHub connector does not independently expose all
branch protection and security configuration details.

These measures establish an initial development security baseline.

They do not establish the security of future Universal Engine
runtime mechanisms.

## 14. Continuous Delivery

Continuous Delivery is intentionally deferred until meaningful
distributable components are available.

Future delivery mechanisms may include:

- Multiplatform build artifacts.
- Libraries and executable distributions.
- SDK packages.
- Release automation.
- Integrity checks.
- Artifact signing.
- Software bills of materials.
- Build provenance.
- Documentation publication.

Continuous Deployment remains optional and dependent on the target
environment.

Delivery and deployment infrastructure must not become mandatory
runtime dependencies of the engine.

## 15. Qualification Limitations

The Bootstrap qualification does not establish:

- Exhaustive C++23 conformance.
- Compatibility with all compilers or platforms.
- Compatibility with every future CMake configuration.
- Full binary reproducibility.
- Stable public API or ABI compatibility.
- Complete runtime security.
- Complete architectural coverage.
- Complete implementation of the foundation decisions.
- Universal Engine 1.0.0 readiness.

The initial implementation contains only the version interface.

Future functionality requires corresponding implementation,
documentation and qualification.

## 16. Qualification Conclusion

The initial development infrastructure and implementation satisfy
the defined Bootstrap qualification scope.

The project has an operational portable build system, a functional
C++ library, automated tests, continuous integration, documented
foundation decisions and established development conventions.

No blocking issue remains within the current implementation scope.

The project is ready to begin Milestone 01 — Fundamental Architecture
after publication of this qualification report.

## 17. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Project Overview (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/README.md)
- [Build Configuration (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/CMakeLists.txt)
- [Build Presets (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/CMakePresets.json)
- [Continuous Integration (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/.github/workflows/ci.yml)
- [Dependabot Configuration (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/.github/dependabot.yml)
