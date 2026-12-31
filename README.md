# Universal Engine

A minimal, universal and extensible computing engine designed to integrate,
execute and compose capabilities across technologies, platforms and environments.

## Vision

Universal Engine aims to provide the fundamental mechanisms required to create,
discover, integrate, communicate with, execute and combine arbitrary compatible
capabilities, regardless of their origin or implementation.

Capabilities may be implemented internally, provided by extensions, exposed
by external systems or composed from existing capabilities.

The engine is designed to be universal by construction rather than through
the accumulation of domain-specific functionality.

The approved [Universal Ecosystem vision](docs/universal-vision.md) defines
long-term universality dimensions and prospective post-1.0 directions.
The [V1 roadmap](docs/roadmap.md) is complete. The [strategic review](docs/universal-vision.md#83-approved-v1-strategic-review-2026-12-26)
led to the Operational Software Platform in v1.1.0. Version 1.2.0 adds
[integration and interoperability](docs/roadmap.md#183-m10---integration-and-interoperability).

## Principles

- Universal abstraction.
- Minimal mandatory core.
- Comprehensive fundamental primitives.
- Recursive and cross-cutting extensibility.
- Implementation independence.
- Bidirectional interoperability.
- Composability.
- Security by design.
- Explicit resource ownership and lifetime.
- Portability.
- Low resource consumption.
- Minimal mandatory dependencies.
- Incremental development and validation.
- Comprehensive, visual and accessible documentation.

## Architecture

Universal Engine is intended to support multiple deployment models, including:

- Embedded libraries.
- Standalone processes.
- Daemons and services.
- Distributed and interconnected instances.

Its extension architecture is designed to accommodate built-in implementations,
native libraries, external processes, communication protocols, runtime
environments, declarative contributions and future integration mechanisms.

No specific application domain is required by the core.

## Development Status

The [1.3.0 qualification candidate](docs/roadmap.md#184-m11---persistent-and-distributed-operation)
adds opt-in foreground operation, private local control, OS supervision
and an explicit checkpoint for one example workload. The remote SDK example
demonstrates how to distinguish refusal, confirmation and an uncertain
outcome after a disconnect. Never replay an uncertain effect automatically.
See [upgrade and rollback](docs/user-guide.md#explicit-upgrade-and-rollback).

The latest stable release is [v1.2.0](https://github.com/GProcess/universal-engine/releases/tag/v1.2.0).
It includes the native C++ foundation, dynamic information and invocation,
explicit authority, execution and interaction primitives, the native C ABI,
trusted extension integration, process isolation, local and optional remote
interaction, and typed recursive composition. The release evidence and limits
are linked from the [roadmap](docs/roadmap.md).

Choose Runtime for the CLI and passive host, SDK for C++ development,
or Complete for both and the optional capacity deployment. All three are
available for Windows x64 (MSVC) and Linux x64 (GCC or Clang).

The separate [Applications archive](examples/interop/Installed.md) runs
two saved plans offline on Linux x64 (GCC) and Windows x64 (MSVC). Native
validation and a Rust parser feed a shared WebAssembly grouping module
that sums measurements in milliseconds or counts log events by severity.
The administrator must approve the deployment and its dependencies.

Check the [verified inventory](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8219008778)
and verify the matching SHA-256 before extraction. The release contains
eleven archives and eleven checksum files. See the
[v1.2.0 SDK guide](https://github.com/GProcess/universal-engine/blob/v1.2.0/docs/sdk-integration.md#minimal-cmake-project)
and [integrated qualification](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8218005496).

The [on-demand host](docs/user-guide.md#optional-operational-host)
starts with an empty catalog. The [capacity deployment](docs/user-guide.md#prebuilt-capacity-deployment)
requires separate administrator approval. For source builds, the host
remains off by default.
See [SDK migration](docs/sdk-integration.md#version-and-abi-stability)
before rebuilding consumers.

The shipped standalone application is a small CLI, not a general-purpose
daemon or service. The SDK provides the foundation mechanisms for compatible
consumers. Platform, isolation, trust and integration guarantees apply only
to their documented profiles. Universal compatibility is a design objective,
not a claim that arbitrary software can already be integrated.

## Technology

- C++23
- Versioned native C ABI
- CMake
- Ninja

Windows is the primary development platform, with parallel Linux validation.
Additional platforms will be supported progressively.

## Build

### Requirements

- CMake 3.25 or later.
- Ninja.
- A compatible C++23 compiler.

### Configure and Build

Configure and build a debug configuration:

```shell
cmake --preset debug
cmake --build --preset debug
```

Configure and build a release configuration:

```shell
cmake --preset release
cmake --build --preset release
```

On Windows, initialize the appropriate compiler environment before
configuring the project.

### Local Configuration

Machine-specific configuration may be defined in
`CMakeUserPresets.json`.

Local presets are not tracked by version control.

When using WSL with sources located on a mounted Windows filesystem,
place generated build files on the native Linux filesystem if
filesystem compatibility or performance requires it.

Use separate build directories for different compilers and
configurations.

## Public C++ API

The public API provides version retrieval, fundamental error
semantics, typed results and controlled file read access.

Development builds additionally provide borrowed and
owned native dynamic information, semantic identities,
versioned descriptors, explicit native associations,
extensible content validation, compatibility assessment
and policy-controlled native conversion composition.

Dynamic contract interfaces support independent definitions,
named information requirements, structural and content
validation, conditions, declarations and optional borrowed
composition.

Contribution interfaces support scoped registration, exact
lookup, reported availability, explicit discovery, scoped resolution and
direct structural binding without implicit authority.
Checked native invocation uses explicit per-call admission, mandatory
property assessment and validated owned outputs.

Protected invocation requires explicit held authority, complete mapping
and current effect-time checks; it does not isolate hostile native code.

```cpp
#include <ue/Version.hpp>

int main()
{
    const auto version = ue::GetVersion();

    return 0;
}
```

The `ue::SVersion` structure contains the major, minor and patch
components of the numeric project version. `ue::GetVersionString()`
returns the complete release identity, including a prerelease suffix
when present, as an immutable view with static backing storage.

Both identities are derived from `CMakeLists.txt` at build time.

Retrieving the version does not require dynamic allocation and
does not throw exceptions.

CMake consumers can link against the `ue::core` target when the
project is included in their build.

See the [V1 source contract](docs/sdk-integration.md#v1-public-source-contract)
and [ABI policy](docs/abi-compatibility.md#v1-compatibility-and-evolution-policy)
for the scope of compatibility from the 1.0.0 release onward.

## Installation and Distribution

The native C++ SDK can be installed from a compatible
build and consumed by independent CMake projects.

```shell
cmake --install build-directory --prefix installation
```

Replace build-directory with the actual build directory.

The installed SDK provides the UniversalEngine
CMake configuration package and the ue::core target.

Release distribution archives can be generated on
supported Windows and Linux environments using:

```shell
cmake --build build-directory --target ue_package
```

The available profiles are Runtime, SDK and Complete.

See [distribution compatibility](docs/distribution-compatibility.md) for
requirements and the installed documentation paths, or start with the
[user guide](docs/user-guide.md) or [SDK guide](docs/sdk-integration.md).

## Testing

Run the tests after configuring and building the project:

```shell
ctest --preset debug
```

For the release configuration:

```shell
ctest --preset release
```

## Performance Qualification

Optional development benchmarks can be enabled using
UE_BUILD_BENCHMARKS.

```shell
cmake -S . -B build/benchmarks -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DUE_BUILD_BENCHMARKS=ON \
    -DBUILD_TESTING=OFF \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF

cmake --build build/benchmarks --target ue_run_native_benchmarks
cmake --build build/benchmarks --target ue_run_process_benchmarks
cmake --build build/benchmarks --target ue_run_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_information_benchmarks
cmake --build build/benchmarks --target ue_run_information_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_representation_benchmarks
cmake --build build/benchmarks --target ue_run_representation_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_conversion_benchmarks
cmake --build build/benchmarks --target ue_run_conversion_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_contract_benchmarks
cmake --build build/benchmarks --target ue_run_contract_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_contribution_benchmarks
cmake --build build/benchmarks --target ue_run_contribution_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_resolution_benchmarks
cmake --build build/benchmarks --target ue_run_resolution_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_invocation_benchmarks
cmake --build build/benchmarks --target ue_run_invocation_allocation_benchmarks
cmake --build build/benchmarks --target ue_run_authority_benchmarks
cmake --build build/benchmarks --target ue_run_authority_allocation_benchmarks
```

The process benchmark requires the standalone application
and a supported Windows or Linux environment.

Benchmark targets are not included in standard installed
distributions.

See the native foundation qualification documentation
for the measurement methodology and limitations.

## Continuous Integration

Continuous integration validates the project on Windows and Linux.

The validation matrix includes:

- MSVC on Windows.
- GCC on Linux.
- Clang on Linux.
- Debug and Release configurations.
- Compilation without test infrastructure.
- Source formatting using the reference clang-format version.

Compiler warnings are treated as errors for project-owned targets
during continuous integration.

To enable this behavior locally:

```shell
cmake --preset debug -DUE_WARNINGS_AS_ERRORS=ON
cmake --build --preset debug
```

GitHub Actions dependencies are pinned to specific commits and
maintained through Dependabot.

Continuous integration must pass before changes are integrated
into the protected main branch.

## Documentation

Choose a reading path below. The links point to the canonical repository
documents; the extracted Runtime and SDK profiles contain selected material,
not a copy of the full repository. Qualification reports describe their
recorded revisions and environments, rather than a promise about every build.

### Start here

- [Distribution and compatibility](docs/distribution-compatibility.md)
- [User guide and CLI quickstart](docs/user-guide.md)
- [Command-line interface reference](docs/initial-cli.md)
- [SDK integration](docs/sdk-integration.md)
- [Standalone application](docs/standalone-application.md)
- [SDK and distribution architecture](docs/sdk-distribution.md)

### Architecture and design

- [Fundamental model](docs/fundamental-model.md)
- [Operational architecture](docs/operational-architecture.md)
- [Implementation architecture](docs/implementation-architecture.md)
- [Foundation decisions](docs/foundation-decisions.md)
- [Long-term ecosystem vision](docs/universal-vision.md)

### Native C++ foundation

- [Error semantics](docs/error-semantics.md)
- [Typed results and contracts](docs/native-results.md)
- [Resources and lifetimes](docs/native-resources.md)
- [Native behavior and invocation](docs/native-behavior.md)
- [Protected file access](docs/initial-authority.md)

### Dynamic information, contributions and authority

- [Dynamic information](docs/dynamic-information.md)
- [Representation extension](docs/representation-extension.md)
- [Conversion and compatibility](docs/conversion-compatibility.md)
- [Dynamic contracts](docs/dynamic-contracts.md)
- [Contribution discovery](docs/contribution-discovery.md)
- [Resolution and binding](docs/resolution-binding.md)
- [Dynamic invocation](docs/dynamic-invocation.md)
- [Authority enforcement](docs/authority-enforcement.md)
- [Delegation, restriction and revocation](docs/delegation-restriction-revocation.md)

### Execution and interaction

- [Execution lifecycle](docs/execution-lifecycle.md)
- [Execution context](docs/execution-context.md)
- [Asynchronous completion](docs/asynchronous-completion.md)
- [Cancellation and temporal semantics](docs/cancellation-temporal-semantics.md)
- [Concurrent execution](docs/concurrent-execution.md)
- [Messages](docs/messages.md)
- [Events](docs/events.md)
- [Streams](docs/streams.md)
- [Flow control](docs/flow-control.md)

### Native extension and ABI

- [Native C ABI](docs/native-c-abi.md)
- [ABI compatibility and negotiation](docs/abi-compatibility.md)
- [Extension discovery and trust](docs/extension-discovery.md)
- [Extension dependencies](docs/extension-dependencies.md)
- [Native extension loading](docs/native-extension-loading.md)
- [Extension activation](docs/extension-activation.md)
- [Contribution publication](docs/extension-publication.md)
- [Extension lifetime and removal](docs/extension-lifetime.md)
- [Controlled replacement](docs/extension-replacement.md)

### Isolation and distributed interaction

- [External processes](docs/external-process.md)
- [Boundary representation and framing](docs/boundary-representation.md)
- [External sessions](docs/external-session.md)
- [Isolation and admission](docs/isolation-admission.md)
- [Windows LPAC](docs/windows-lpac.md)
- [Linux native isolation](docs/linux-native-isolation.md)
- [Resource control](docs/resource-control.md)
- [Local multi-instance interaction](docs/local-multi-instance.md)
- [Remote distributed interaction](docs/remote-distributed-interaction.md)

### Composition and recursive extension

- [Composition contracts](docs/composition-contracts.md)
- [Sequence composition](docs/sequence-composition.md)
- [Structured control](docs/structured-control.md)
- [Recursive composition](docs/recursive-composition.md)
- [Custom extension points](docs/custom-extension-points.md)
- [Extension-provided loading](docs/extension-provided-loading.md)
- [Extension-provided execution](docs/extension-provided-execution.md)
- [Extension-provided interaction](docs/extension-provided-interaction.md)
- [Extension-provided authority](docs/extension-provided-authority.md)

### Development and qualification history

- [Coding standards](docs/coding-standards.md)
- [Implementation roadmap](docs/roadmap.md)
- [Bootstrap qualification](docs/bootstrap-qualification.md)
- [Native foundation qualification](docs/native-foundation-qualification.md)
- [Dynamic foundation qualification](docs/dynamic-foundation-qualification.md)
- [Execution and interaction qualification](docs/execution-interaction-qualification.md)
- [Native extension qualification](docs/native-extension-integration-qualification.md)
- [Isolation and distributed qualification](docs/isolation-distributed-qualification.md)
- [Composition and recursive qualification](docs/composition-recursive-qualification.md)

For confidential vulnerability reporting, follow [SECURITY.md](SECURITY.md).
Do not disclose sensitive details in public issues.

## Development workflow

The repository is the operational source of truth for development and continuity.
See [AGENTS.md](AGENTS.md), the [active workflow](development/WORKFLOW.md),
[development continuity](development/CONTINUITY.md) and the
[workflow changelog](development/CHANGELOG.md). Public releases follow the
[unified versioning policy](development/VERSIONING.md); workflow revisions
are tracked by Git without separate version numbers. Material architectural
decisions remain collaborative; qualified integration uses dedicated branches.

## License

Universal Engine is licensed under the Apache License, Version 2.0.

See [LICENSE](LICENSE) for details.
