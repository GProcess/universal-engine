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
The current [implementation roadmap](docs/roadmap.md) through 1.0 remains
unchanged; prospective products do not expand its scope.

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

The official [v0.6.0 release](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0) integrates M07 typed composition and
recursive extension: compatible dynamic operations, conditional control,
bounded repetition, reusable compositions and custom extension points
with specialized loading, execution, interaction and authority mechanisms.
See [M07 integrated qualification](docs/composition-recursive-qualification.md)
for the scope, evidence map and limitations, and the [publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481).
M08 foundation qualification is planned; version 1.0 is not yet qualified.

The M06 isolation and distributed interaction foundation provides trusted
external processes, portable local IPC, platform-specific confinement and
resource restrictions, mediated effects, authenticated local and optional
TCP/TLS 1.3 remote instance interaction. See
[M06 integrated qualification](docs/isolation-distributed-qualification.md).

Universal Engine is currently in its initial development phase.

Version 0.1.0 establishes the initial qualified native
foundation of Universal Engine.

It provides fundamental error and result semantics,
resource ownership, native invocation, initial authority
enforcement, a standalone CLI and an installable C++ SDK.

Version 0.2.0 introduces native dynamic
information representations with explicit borrowing,
ownership, checked access and optional cloning.

Development builds also provide versioned semantic identities,
custom native representations, explicit associations and
provider-defined content validation.

Development builds additionally provide representation
compatibility assessment, explicit native conversions,
conditional guarantees and conversion composition.

Development builds also provide independently versioned
dynamic contracts, named argument validation, relational
conditions, declared effects, authority requirements and
mandatory property assessment with optional composition.

Development builds also provide independently versioned
contributions, open contribution kinds, optional contract
associations, scoped registration and explicit discovery.

Development builds also provide directional contract comparison,
explicit and automatic contribution resolution, and direct structural binding.

Development builds also provide checked synchronous native dynamic
invocation, owned named outputs and explicit composition.

Development builds also provide exact protected-operation associations,
move-only held grants, explicit authority scopes, complete effect mapping,
and mediated protected invocation within the trusted native boundary.

Development builds also provide controlled issuance, bounded delegation,
monotonic expiry, explicit restriction and issuer-controlled revocation
within the trusted synchronous native boundary.

The integrated dynamic foundation scenarios now demonstrate
custom representation, explicit conversion, contribution resolution,
checked invocation and restricted authority from an external SDK consumer.

The M03 foundation is qualified and released as version 0.2.0.
See [Dynamic Foundation Qualification](docs/dynamic-foundation-qualification.md)
for evidence and scope.

Development builds add an optional native execution lifecycle record.
It does not schedule or execute work or imply an outcome or authority.
See [Execution Lifecycle](docs/execution-lifecycle.md) for the contract.

Development builds also add an optional borrowed execution context with explicit
information and authority restriction. See [Execution Context](docs/execution-context.md)
for the native interface, lifetime and qualification infrastructure.

Development builds add optional native one-shot asynchronous completion.
See [Asynchronous Completion](docs/asynchronous-completion.md) for typed
outcomes, explicit worker ownership and observation semantics.

Development builds add cooperative cancellation and monotonic deadlines.
See [Cancellation and Temporal Semantics](docs/cancellation-temporal-semantics.md)
for explicit stop requests, acknowledgement and non-consuming timed waits.

Development builds add optional native concurrent execution and stop-aware
condition observation. See [Concurrent Execution](docs/concurrent-execution.md)
for explicit worker ownership, synchronization, lifetimes and limits.

Development builds also provide optional bounded local message channels with
explicit ownership transfer. See [Messages](docs/messages.md) for admission,
reception, FIFO ordering, saturation and closure semantics.

Development builds also provide optional bounded local event sources.
See [Events](docs/events.md) for shared payloads, explicit subscriptions,
atomic admission and retirement semantics.

Development builds also provide optional bounded local byte streams.
See [Streams](docs/streams.md) for partial transfers, progressive FIFO
exchange and explicit end-of-stream semantics.

Optional waiting variants add backpressure, cancellation and deadlines.
See [Flow Control](docs/flow-control.md) for known progress and explicit
outcome and effect observations.

Version 0.3.0 established the M04 foundation.
See [Execution and Interaction Qualification](docs/execution-interaction-qualification.md)
for the integrated scenarios and scope. Official release publication is separate.

Universal compatibility is a design objective that must be demonstrated through
representative implementations and conformance tests.

## Technology

- C++23
- C ABI (planned)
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
components of the project version.

The version is defined in `CMakeLists.txt` and propagated to the
library at build time.

Retrieving the version does not require dynamic allocation and
does not throw exceptions.

CMake consumers can link against the `ue::core` target when the
project is included in their build.

Public interfaces remain subject to evolution before version 1.0.0.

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

See the SDK integration and distribution compatibility
documentation for requirements and usage instructions.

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

- [Native Extension and Integration Qualification](docs/native-extension-integration-qualification.md)

- [Foundation Decisions](docs/foundation-decisions.md)
- [Coding Standards](docs/coding-standards.md)
- [Bootstrap Qualification](docs/bootstrap-qualification.md)
- [Fundamental Model](docs/fundamental-model.md)
- [Operational Architecture](docs/operational-architecture.md)
- [Implementation Architecture](docs/implementation-architecture.md)
- [Implementation Roadmap](docs/roadmap.md)
- [Fundamental Error Semantics](docs/error-semantics.md)
- [Typed Results and Native Contracts](docs/native-results.md)
- [Native Resource and Lifetime Semantics](docs/native-resources.md)
- [Native Behavior and Invocation](docs/native-behavior.md)
- [Initial Authority and Protected Access](docs/initial-authority.md)
- [First Standalone Application](docs/standalone-application.md)
- [Initial Command-Line Interface](docs/initial-cli.md)
- [SDK Integration](docs/sdk-integration.md)
- [Distribution Compatibility](docs/distribution-compatibility.md)
- [SDK and Distribution Foundation](docs/sdk-distribution.md)
- [Native Foundation Qualification](docs/native-foundation-qualification.md)
- [Dynamic Information and Representation](docs/dynamic-information.md)
- [Semantic Types and Representation Extension](docs/representation-extension.md)
- [Conversion and Compatibility](docs/conversion-compatibility.md)
- [Dynamic Contracts](docs/dynamic-contracts.md)
- [Contribution Registration and Discovery](docs/contribution-discovery.md)
- [Resolution and Binding](docs/resolution-binding.md)
- [Dynamic Invocation](docs/dynamic-invocation.md)
- [Authority Enforcement](docs/authority-enforcement.md)
- [Delegation, Restriction and Revocation](docs/delegation-restriction-revocation.md)
- [Dynamic Foundation Qualification](docs/dynamic-foundation-qualification.md)
- [Execution Lifecycle](docs/execution-lifecycle.md)
- [Execution Context](docs/execution-context.md)
- [Asynchronous Completion](docs/asynchronous-completion.md)
- [Cancellation and Temporal Semantics](docs/cancellation-temporal-semantics.md)
- [Concurrent Execution](docs/concurrent-execution.md)
- [Messages](docs/messages.md)
- [Events](docs/events.md)
- [Streams](docs/streams.md)
- [Flow Control](docs/flow-control.md)
- [Execution and Interaction Qualification](docs/execution-interaction-qualification.md)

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
