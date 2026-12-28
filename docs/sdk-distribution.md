# SDK and Distribution Foundation

## 1. Purpose

Task 029 establishes the initial installable,
relocatable and distributable Universal Engine
native C++ foundation.

For current consumption, start with [SDK integration](sdk-integration.md)
and [distribution compatibility](distribution-compatibility.md).
Sections 11–15 record the original delivery pipeline, measurements
and limits of Task 029. Use the [roadmap](roadmap.md) for the status
of later qualification.

The distribution architecture reuses the existing
engine and application implementations.

It does not introduce additional runtime mechanisms
or mandatory third-party dependencies.

## 2. Distribution Architecture

```mermaid
flowchart TD
    Source["Source revision"]
    Build["Native build"]
    Core["ue_core"]
    App["ue_app"]
    Install["CMake installation"]
    Runtime["Runtime profile"]
    SDK["SDK profile"]
    Complete["Complete profile"]

    Source --> Build
    Build --> Core
    Build --> App

    Core --> Install
    App --> Install

    Install --> Runtime
    Install --> SDK
    Install --> Complete
```

The distribution mechanism is independent of engine
runtime execution.

All profiles reuse the same compiled components.

## 3. Implementation Structure

| File | Responsibility |
| --- | --- |
| cmake/Install.cmake | Installation rules |
| cmake/UniversalEngineConfig.cmake.in | Installed package configuration |
| cmake/Distribution.cmake | Build metadata and packaging target |
| cmake/Package.cmake | Archive generation and qualification |
| examples/sdk-consumer/CMakeLists.txt | Independent consumer configuration |
| examples/sdk-consumer/Main.cpp | Representative SDK consumption |
| tests/SdkTests.cmake | Installed and extracted SDK qualification |
| .github/workflows/distribution.yml | Automated artifact delivery |

No existing production C++ implementation is modified.

## 4. Installation Model

Installation uses standard CMake facilities and
GNUInstallDirs.

Installation destinations remain relative to the
installation prefix.

The build interface and installed interface expose
their respective include directories.

The initial installation components are:

| Component | Responsibility |
| --- | --- |
| Common | License, compatibility information and build metadata |
| Runtime | Standalone CLI, guide and optional passive host with examples and notice |
| SDK | Static library, public headers, CMake package, examples and linked technical documentation |
| Capacity | Separately bound host, two dormant producers and receipt examples in enabled Complete builds |
| Documentation | Additional Complete-only documentation |

Individual component installation does not
automatically install other components.

Application and test building remain independently
configurable.

## 5. Native SDK

The SDK provides the supported native C++ interfaces and the installed
headers required to consume them. The separate native extension C ABI
is described below.

The exported CMake target retains the ue::core
identity through EXPORT_NAME and namespace export.

Independent applications consume the installed
package using find_package in CONFIG mode.

The imported target propagates the required
C++23 language feature.

```mermaid
flowchart TD
    Consumer["Independent consumer"]
    Config["UniversalEngineConfig.cmake"]
    Target["Imported ue::core"]
    Headers["Installed public headers"]
    Library["Installed static library"]

    Consumer --> Config
    Config --> Target

    Target --> Headers
    Target --> Library
```

Source-tree-only implementation headers are not required. The installed
SDK includes necessary detail headers; their presence does not make them
independent public source contracts. See the [V1 public source contract](sdk-integration.md#v1-public-source-contract).

The package uses numeric ExactVersion compatibility plus complete
release identity selection. See [SDK integration](sdk-integration.md)
for explicit prerelease selection and refusal.

Version matching does not guarantee ABI compatibility.

Compatible compiler, standard library, runtime,
architecture and build configuration requirements
remain applicable.

The native C++ API and the [versioned extension C ABI](native-c-abi.md)
are separate integration mechanisms. The extension query uses ABI 1.0,
independent of the CMake package version.

The optional `remote` component adds `ue::remote` on Windows and Linux.
It requires OpenSSL 3.0 or later with SSL and Crypto and links Winsock
on Windows. Consumers that request only `ue::core` do not need OpenSSL
for package discovery.

## 6. Relocation Qualification

The installed SDK test performs the following operations:

```mermaid
flowchart TD
    Install["Install Common and SDK"]
    Relocate["Move installation directory"]
    Copy["Copy independent consumer source"]
    Reject["Reject incompatible package version"]
    Find["Find exact installed package"]
    Build["Compile and link consumer"]
    Execute["Execute consumer"]
    Verify["Verify output and behavior"]

    Install --> Relocate
    Relocate --> Copy
    Copy --> Reject
    Reject --> Find
    Find --> Build
    Build --> Execute
    Execute --> Verify
```

The original installation directory is removed
from its previous location through relocation.

The discovered package configuration path is checked.

The consumer uses the same compiler and build
configuration as the SDK producer.

The representative consumer exercises:

- Version retrieval.
- Fundamental error semantics.
- Typed results.
- Rejection of unauthorized resource access.
- Trusted authority issuance.
- Protected resource reading.
- End-of-file behavior.
- Explicit resource closure.

The SDK test remains operational without the
standalone application.

## 7. Distribution Profiles

| Component | Runtime | SDK | Complete |
| --- | --- | --- | --- |
| Common | Yes | Yes | Yes |
| Runtime | Yes | No | Yes |
| SDK | No | Yes | Yes |
| Capacity (when enabled) | No | No | Yes |
| Documentation | No | No | Yes |

Runtime and SDK are independently usable profiles. The standard
distribution jobs explicitly enable the host and verify the producer pair before enabling the Complete capacity component. Source builds require
both `UE_BUILD_APP` and `UE_BUILD_HOST` for host packaging. Archive
checks run the extracted host against the shipped examples and require
a refusal before any unapproved call. SDK includes the references needed
for offline navigation. Complete adds the remaining documentation under
the same `docs/` hierarchy, without duplicating files owned by another
component. The [distribution compatibility guide](distribution-compatibility.md)
explains the installed paths and migration from earlier flat names.

Complete combines all currently qualified standard
components and technical documentation.

When application building is disabled, the packaging
target produces only the SDK profile.

Complete does not imply the inclusion of every possible
future domain extension.

## 8. Archive Formats and Identification

The initial distribution environments are:

| Platform | Architecture | Toolchain | Format |
| --- | --- | --- | --- |
| Windows | x64 | MSVC | ZIP |
| Linux | x64 | GCC | TAR.GZ |
| Linux | x64 | Clang | TAR.GZ |

Initial archives use Release configurations.

Local Debug installations remain available.

Archive names follow this structure:

```text
universal-engine-{version}-{platform}-{architecture}-{toolchain}-{configuration}-{profile}.{format}
```

The archive is accompanied by a SHA-256 checksum file.

The package generation target is:

```shell
cmake --build build-directory --target ue_package
```

The resulting archives are placed under:

```text
build-directory/distribution/Release/
```

Packaging does not require BUILD_TESTING to be enabled.

## 9. Build Metadata

Each distribution profile includes build-info.txt.

The metadata records the engine version, source
revision when available, source state, target system,
architecture, compiler, compiler version, CMake version,
language standard and build configuration.

Source metadata is collected at configuration time.

A clean state identifies an observed clean Git
working tree at that time.

A dirty state indicates that the recorded Git revision
does not uniquely identify the actual source contents.

An unknown state indicates unavailable Git information.

Git is optional for building from source.

Metadata may become stale when sources change after
configuration without reconfiguration.

The automated distribution workflow uses a fresh
checkout and verifies the recorded revision and
source state.

These metadata do not constitute authenticated
provenance attestations.

## 10. Distribution Qualification

```mermaid
flowchart TD
    Stage["Clean component installation"]
    Inventory["Verify staged inventory"]
    Archive["Generate archive"]
    Hash["Generate and verify SHA-256"]
    Extract["Extract archive"]
    Compare["Compare extracted inventory and file hashes"]
    Runtime["Applicable CLI scenarios"]
    SDK["Applicable independent SDK consumer"]
    Deliver["Qualified artifact directory"]

    Stage --> Inventory
    Inventory --> Archive
    Archive --> Hash
    Hash --> Extract
    Extract --> Compare
    Compare --> Runtime
    Compare --> SDK
    Runtime --> Deliver
    SDK --> Deliver
```

The packaging script verifies the exact expected
file inventory before and after archive extraction.

Each extracted file is compared with its staged
counterpart using SHA-256.

Applicable runtime profiles execute representative
identity, help, version and binary transfer scenarios.

Applicable SDK profiles configure, compile and
execute an independent consumer.

The final artifact directory is populated only
after all applicable profiles succeed.

Checksum verification establishes integrity relative
to the expected digest, not publisher authentication.

## 11. Automated Delivery

At Task 029 the CI workflow retained its eight jobs and required
check identities. The diagram summarizes that delivery path.

The new SDK test is included automatically in
applicable CTest executions.

The separate Distribution workflow provides three
Release packaging jobs.

```mermaid
flowchart TD
    Revision["Git revision"]
    CI["Continuous Integration"]
    CD["Continuous Delivery"]
    Tests["Build and test validation"]
    Package["Build, test and package"]
    Metadata["Verify metadata and checksums"]
    Artifacts["GitHub Actions artifacts"]

    Revision --> CI
    Revision --> CD

    CI --> Tests
    CD --> Package
    Package --> Metadata
    Metadata --> Artifacts
```

The workflow reuses the local packaging target.

GitHub Actions dependencies are pinned to specific
commits.

Workflow repository permissions are read-only.

Generated artifacts have an initial retention
period of fourteen days.

Pull request artifacts are qualification outputs,
not official trusted releases.

Official release publication remains a separate
controlled operation.

Remote workflow qualification is pending at the
time of the initial local qualification.

## 12. Local Qualification

| Environment | Build | CTest | CTest time |
| --- | --- | --- | --- |
| MSVC Debug | Passed | 23/23 | 5.58 s |
| MSVC Release | Passed | 23/23 | 4.82 s |
| GCC Debug | Passed | 25/25 | 2.35 s |
| GCC Release | Passed | 25/25 | 1.89 s |
| Clang Debug | Passed | 25/25 | 2.71 s |
| Clang Release | Passed | 25/25 | 2.39 s |
| MSVC without application | Passed | 7/7 | 3.75 s |
| GCC without application | Passed | 7/7 | 1.43 s |

The application-enabled and library-only configurations
without testing also built successfully on Windows
and Linux.

The complete local qualification produced:

- Twelve successful build configurations.
- 160 successful CTest executions.
- Eight successful installed SDK tests.
- Five successful distribution configurations.
- Eleven qualified archives.
- Eleven verified archive checksums.
- Twenty-four successful extracted CLI scenarios.
- Eight successful extracted SDK consumers.
- Three successful Linux source metadata checks.

The CTest durations are infrastructure measurements,
not application performance benchmarks.

## 13. Distribution Measurements

The following archive sizes were measured before
adding this final qualification document.

All sizes are expressed in bytes.

| Compiler | Runtime | SDK | Complete |
| --- | ---: | ---: | ---: |
| MSVC | 32686 | 81366 | 216632 |
| GCC | 22633 | 17375 | 124212 |
| Clang | 21065 | 16137 | 122145 |

Library-only SDK distributions:

| Environment | Archive size |
| --- | ---: |
| Windows MSVC | 81382 |
| Linux GCC | 17367 |

The measured profiles contained five Runtime files,
fifteen SDK files and thirty-three Complete files.

The Complete profile inventory evolves with the
technical documentation.

Adding this document increases the expected
Complete file inventory by one.

Archive sizes do not establish executable memory
consumption, installed storage consumption or
runtime performance.

## 14. Runtime Dependencies

The inspected local executables use native
dynamic runtime dependencies.

These dependencies are not bundled in the
initial archives.

Observed Windows DLL dependencies and Linux
symbol version requirements are documented in
distribution-compatibility.md.

The observed dependencies do not establish
universal binary compatibility.

The native C++ SDK requires a compatible
consumer toolchain.

## 15. Qualification Boundaries

Task 029 provides additional evidence for:

- Q-01: Direct native invocation using C++ types.
- Q-04: Owned resource and borrowed reference.
- Q-08: Initial authority enforcement.
- Q-26: External native library integration.
- Q-27: Standalone executable and CLI.
- Q-29: Multiplatform operation.

Task 030 recorded the [native foundation qualification](native-foundation-qualification.md).

The original Task 029 checks alone did not establish the following
additional guarantees.

- Universal binary compatibility.
- Operation on every clean target installation.
- Reproducible binary generation.
- Authenticated provenance.
- Digital signatures.
- A complete software bill of materials.
- General untrusted native code isolation.
- Complete runtime dependency qualification.

The packaging scripts operate on trusted local
build outputs and development configuration.

They are not general-purpose archive processing
mechanisms for hostile inputs.

## 16. Technical Decisions

| ID | Decision |
| --- | --- |
| SDK-26-01 | Reuse standard CMake installation mechanisms. |
| SDK-26-02 | Use relative configurable installation destinations following platform conventions. |
| SDK-26-03 | Distribute necessary libraries and public headers without private implementation headers. |
| SDK-26-04 | Provide the UniversalEngine CMake configuration package. |
| SDK-26-05 | Preserve ue::core as the source and installed target identity. |
| SDK-26-06 | Support SDK relocation without original source or build directory dependencies. |
| SDK-26-07 | Establish exact version matching for initial native C++ packages. |
| SDK-26-08 | Document relevant toolchain, ABI, runtime and configuration compatibility requirements. |
| SDK-26-09 | Preserve independent application and test build options. |
| SDK-26-10 | Provide a minimal Runtime distribution profile. |
| SDK-26-11 | Provide a minimal SDK distribution profile. |
| SDK-26-12 | Provide a Complete profile containing qualified standard components and documentation. |
| SDK-26-13 | Initially use ZIP archives on Windows and TAR.GZ archives on Linux. |
| SDK-26-14 | Distribute necessary dependencies proportionally and respect redistribution conditions. |
| SDK-26-15 | Identify artifacts by version, platform, architecture, toolchain, configuration and profile. |
| SDK-26-16 | Include descriptive build metadata and available source revision information. |
| SDK-26-17 | Generate and verify SHA-256 archive checksums without claiming publisher authentication. |
| SDK-26-18 | Introduce automated delivery without changing existing required CI job identities. |
| SDK-26-19 | Qualify independent consumption of the installed and relocated SDK. |
| SDK-26-20 | Verify distribution content, integrity, extraction, applicable compatibility and functionality. |

## 17. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Initial Command-Line Interface](initial-cli.md)
- [SDK Integration](sdk-integration.md)
- [Distribution Compatibility](distribution-compatibility.md)
