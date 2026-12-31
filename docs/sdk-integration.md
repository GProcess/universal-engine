# SDK Integration

## Overview

The Universal Engine native SDK provides the installed headers,
compiled static library and CMake package for compatible external
C++ applications. The separate [native extension C ABI](native-c-abi.md)
provides versioned C interfaces. The [V1 public source contract](#v1-public-source-contract)
distinguishes supported interface families from installed implementation
details.

The standalone application is not required for SDK
consumption.

## Requirements

- CMake 3.25 or later.
- A compatible C++23 compiler and standard library.
- A compatible operating system and CPU architecture.
- Compatible compiler ABI and runtime libraries.
- Compatible build configuration and ABI-affecting options.

The package version does not establish binary compatibility
between different toolchains or runtime environments.

Debug and Release libraries must not be assumed to be
interchangeable.

Use the [V1 source contract](#v1-public-source-contract) to identify
supported interfaces. The compatibility commitment starts with the
official 1.0.0 release.

## Installation from a Build

Configure and build Universal Engine before installation.

For example, install the Common and SDK components from
a Release build:

```shell
cmake --install build-directory --prefix sdk --component Common
cmake --install build-directory --prefix sdk --component SDK
```

Replace build-directory with the actual build directory.

Use a separate installation prefix for each incompatible
toolchain or build configuration.

Component-specific installation does not automatically
install the other components.

## External CMake Integration

The shared dynamic foundation example consists of
`DynamicFoundation.hpp` and `DynamicFoundation.cpp`.
It is compiled by the external SDK consumer and the integrated
test suite. It defines custom native representations, explicit
conversion, executable contributions and mediated protected
resource interactions without modifying the engine.
See [Dynamic Foundation Qualification](dynamic-foundation-qualification.md)
for the scenario matrix and limitations.

The independent composition consumer demonstrates bounded typed graph
validation and explicit binding without execution. See
[Composition Contracts](composition-contracts.md).
The separate sequence consumer demonstrates actual ordered execution,
borrowed inputs and move-only result ownership through existing
invocations. See [Sequence Composition](sequence-composition.md).
The control consumer demonstrates explicit typed branches, bounded repetition
and retained state ownership. See [Structured Control](structured-control.md).
The recursive consumer demonstrates explicit versioned nested contributions,
aggregate bounds and retained output ownership. See
[Recursive Composition](recursive-composition.md).
The point consumer introduces a typed extension point, registers compatible
providers and demonstrates checked consumption and stale-binding refusal.
See [Custom Extension Points](custom-extension-points.md).
The deferred executor consumer demonstrates a separately compiled executor,
host-owned worker, typed target result and actual joined termination.
See [Extension-provided Execution](extension-provided-execution.md).
The framed interaction consumer demonstrates an independent codec and
two typed participants exchanging data through bounded native streams.
See [Extension-provided Interaction](extension-provided-interaction.md).
The restrictive policy consumer demonstrates an independent authority
policy selecting held grants before an actual mediated protected effect.
See [Extension-provided Authority](extension-provided-authority.md).
The native loading consumer also runs the continuous M07 scenario
while its native publication lease remains live.
See [Composition and Recursive Extension Qualification](composition-recursive-qualification.md).

The installed SDK consumer also demonstrates the optional native
execution lifecycle record, including refusal of an invalid transition.
The record requires external synchronization for concurrent access
involving a write. See [Execution Lifecycle](execution-lifecycle.md)
for the state graph, ownership rules and limitations.

The consumer also demonstrates explicit execution context selection for a
protected resource, including rejection of a foreign grant. See
[Execution Context](execution-context.md) for borrowing and authority rules.

The consumer demonstrates immediate and deferred native completion with
an explicitly owned worker, linked privately to Threads::Threads. See
[Asynchronous Completion](asynchronous-completion.md) for result and lifetime rules.

The consumer also demonstrates an explicit stop request after an expired wait,
worker acknowledgement and a nested cancellation outcome. See
[Cancellation and Temporal Semantics](cancellation-temporal-semantics.md).

The consumer also demonstrates a move-only native ExecutionWorker,
stop-aware condition observation, explicit join and a separately published
business result. Native concurrency users link Threads::Threads privately;
ue::core does not impose a thread runtime on all consumers. See
[Concurrent Execution](concurrent-execution.md).

The consumer also demonstrates a bounded local message channel, retained
ownership on full rejection, permanent close and FIFO drain. See
[Messages](messages.md). The optional native channel uses private thread
linkage when required by the platform; the core does not impose it.

The consumer also demonstrates a bounded event source, explicit subscriptions,
shared payload identity, collective rejection and retirement. See
[Events](events.md).

The consumer also demonstrates a bounded byte stream with partial writes,
partial reads and stable EOF after draining. See [Streams](streams.md).

The consumer also demonstrates optional waiting messages, events and
streams, an expired wait, exact partial progress and indeterminate
observations. See [Flow Control](flow-control.md).
The shared [execution and interaction qualification](execution-interaction-qualification.md)
scenario also runs in the independent SDK consumer.

A compatible independent project can consume the installed
SDK through find_package.

Save the following as `CMakeLists.txt` in a new directory outside the
installation. Use the exact version and package directory from the
selected SDK, not a version inferred from its major number.

### Minimal CMake project

```cmake
cmake_minimum_required(VERSION 3.25)

project(ExternalApplication LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT UE_REQUIRED_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-rc\\.[1-9][0-9]*)?$")
    message(FATAL_ERROR "Set UE_REQUIRED_VERSION to the complete SDK version.")
endif()
set(ue_required_numeric_version "${CMAKE_MATCH_1}")
set(UniversalEngine_REQUIRED_RELEASE_VERSION "${UE_REQUIRED_VERSION}")

if(NOT DEFINED UE_SDK_CONFIG_DIR OR UE_SDK_CONFIG_DIR STREQUAL "")
    message(FATAL_ERROR "Set UE_SDK_CONFIG_DIR to the SDK package directory.")
endif()

find_package(UniversalEngine "${ue_required_numeric_version}" EXACT CONFIG REQUIRED
    PATHS "${UE_SDK_CONFIG_DIR}"
    NO_DEFAULT_PATH
)

file(REAL_PATH "${UniversalEngine_CONFIG}" actual_config)
file(REAL_PATH "${UE_SDK_CONFIG_DIR}/UniversalEngineConfig.cmake" expected_config)
if(NOT actual_config STREQUAL expected_config)
    message(FATAL_ERROR "Unexpected Universal Engine package location.")
endif()

add_executable(external_app Main.cpp)

target_link_libraries(external_app PRIVATE
    ue::core
)
```

The imported target supplies the public include directories,
compiled library location and C++ language requirements. This example
restricts package discovery to the designated installation. For other
projects, CMake also supports `CMAKE_PREFIX_PATH` and
`UniversalEngine_DIR`.

## Public Interface

Save the following as `Main.cpp` beside `CMakeLists.txt`.

### Minimal program

```cpp
#include <ue/Version.hpp>

#include <iostream>

int main()
{
    std::cout << "Universal Engine " << ue::GetVersionString() << '\n';

    return 0;
}
```

### Configure, build and run

Use a compatible toolchain and Ninja. On Windows, initialize the
matching MSVC developer environment first. From the directory containing
the two files, configure a Release consumer for the 1.3.0 SDK.

```shell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUE_REQUIRED_VERSION=1.3.0 -DUE_SDK_CONFIG_DIR="/path/to/sdk/lib/cmake/UniversalEngine"
cmake --build build
```

Replace the directory and version with those of the selected SDK. The
package directory contains `UniversalEngineConfig.cmake`; the library
installation directory may differ from `lib`. Match the SDK build
configuration and compiler rather than assuming Debug/Release or
cross-toolchain binary compatibility.

Run `./build/external_app` on Linux or `.\build\external_app.exe` in
PowerShell on Windows. The program prints the linked engine's complete
release identity (for example `Universal Engine 1.3.0`).
Compare it with the selected package version. An incompatible exact
package version must be rejected during configuration.

### Product version reference

Include `ue/Version.hpp` and link the installed `ue::core` target.

| Declaration | Contract |
| --- | --- |
| `ue::SVersion` | Aggregate value with three public uint32_t members: Major, Minor and Patch, each default-initialized to zero. |
| `ue::GetVersion() noexcept` | Returns an SVersion by value with the numeric product version compiled into the linked core. The nodiscard declaration makes an ignored result diagnosable. |
| `ue::GetVersionString() noexcept` | Returns an immutable std::string_view of the complete release identity with static backing storage; no allocation or authority required. |

A default-constructed SVersion is not a version query. The return value
contains the three numeric components, not a package-location receipt,
pre-release label, native ABI identity or wire/schema version. The query
requires no input, authority grant, native adapter or borrowed owner.
Compare GetVersionString() against the selected package's full identity, and
apply the separate [ABI compatibility policy](abi-compatibility.md).

The following overview introduces selected public C++ interfaces.
The V1 public source contract below contains the broader installed
interface inventory:

| Header | Responsibility |
| --- | --- |
| ue/Version.hpp | Engine version |
| ue/foundation/Error.hpp | Fundamental error semantics |
| ue/foundation/Result.hpp | Typed results |
| ue/authority/FileReadAccess.hpp | Controlled file read access |
| ue/information/ValueView.hpp | Read-only dynamic borrowing |
| ue/information/MutableValueView.hpp | Mutable dynamic borrowing |
| ue/information/Value.hpp | Owned dynamic information and optional cloning |
| ue/information/Identity.hpp | Canonical semantic, representation, conversion, contract, property, contribution, kind and extension identities |
| ue/information/Descriptor.hpp | Versioned semantic and representation descriptors |
| ue/information/NativeRepresentation.hpp | Native associations and optional validation |
| ue/information/SemanticValue.hpp | Borrowed and owned semantic information |
| ue/information/Compatibility.hpp | Representation comparison and compatibility states |
| ue/information/ConversionDescriptor.hpp | Versioned conversion definitions and guarantees |
| ue/information/ConversionPolicy.hpp | Explicit conversion requirements |
| ue/information/NativeConversion.hpp | Checked native conversion and conditional assessment |
| ue/information/ConversionChain.hpp | Explicit conversion path assessment and composition |
| ue/contract/ContractDescriptor.hpp | Contract identity and version |
| ue/contract/InformationRequirement.hpp | Named representation and presence requirement |
| ue/contract/ContractSignature.hpp | Ordered input and output definitions |
| ue/contract/ArgumentValidation.hpp | Named argument structure and content validation |
| ue/contract/ContractConditions.hpp | Preconditions, postconditions and boundary invariants |
| ue/contract/ContractDeclarations.hpp | Effects, authority requirements and guarantees |
| ue/contract/ContractView.hpp | Optional borrowed composition |
| ue/contributions/ContributionDescriptor.hpp | Versioned contribution description and optional origin |
| ue/contributions/ContributionView.hpp | Borrowed common description and optional contract |
| ue/contributions/ContributionCatalog.hpp | Scoped registration, removal and discovery |
| ue/contributions/ContributionQuery.hpp | Availability and explicit discovery criteria |
| ue/contract/ContractCompatibility.hpp | Directional contract comparison |
| ue/contributions/ContributionResolution.hpp | Eligibility and scoped resolution |
| ue/contributions/ContributionBinding.hpp | Checked borrowed structural binding |
| ue/invocation/InvocationEndpoint.hpp | Native executable association, lookup and admission |
| ue/invocation/InvocationOutputs.hpp | Checked construction and owned named outputs |
| ue/invocation/Invocation.hpp | Checked invocation, policies and phase-aware outcomes |
| ue/authority/ProtectedOperation.hpp | Owned protected native operation association |
| ue/authority/AuthorityGrant.hpp | Direct and controlled held grants, restrictions, delegation, revocation and borrowed scopes |
| ue/authority/EffectBindings.hpp | Complete effect mapping and authority checks |
| ue/invocation/ProtectedInvocation.hpp | Mediated protected invocation and effect access |

The information representation, dynamic contract and contribution headers
were introduced during development toward version 0.2.0. They are not
present in the original published 0.1.0 SDK.

Native dynamic information requires compatible C++ RTTI,
lifetime management and ABI environments.

The following technical references are included with the SDK and Complete
profiles under the same documentation hierarchy:

- [Dynamic information](dynamic-information.md): native information
  contracts and limitations.
- [Representation extension](representation-extension.md): semantic
  identity, association, validation and lifetime.
- [Conversion compatibility](conversion-compatibility.md): conversion
  policies, conditional guarantees, composition and lifetime.
- [Dynamic contracts](dynamic-contracts.md): definitions, validation,
  declarations, composition and lifetime.
- [Contribution discovery](contribution-discovery.md): scoped
  registration, availability, discovery and lifetime.
- [Resolution and binding](resolution-binding.md): comparison,
  selection, policies, binding and lifetime.
- [Dynamic invocation](dynamic-invocation.md): executable association,
  admission, owned outputs, invocation, composition and lifetime.
- [Authority enforcement](authority-enforcement.md): protected operations,
  held authority, effect mappings, composition, enforcement and lifetime.
- [Delegation, restriction and revocation](delegation-restriction-revocation.md):
  controlled grants, separate revokers, bounded delegation, expiry,
  ancestry checks and synchronization.

Source-tree-only implementation headers are not part of the SDK.
Required detail headers are installed for the supported interfaces;
installation alone does not make them independent public contracts.

## Integration Architecture

```mermaid
flowchart TD
    Consumer["External C++ application"]
    Package["UniversalEngine CMake package"]
    Target["Imported ue::core target"]
    Headers["Public headers"]
    Library["Static engine library"]
    Environment["Compatible native runtime"]

    Consumer --> Package
    Package --> Target

    Target --> Headers
    Target --> Library

    Library --> Environment
```

## Included Example

The SDK includes an independent CMake project under
its shared data directory:

```text
examples/sdk-consumer/
```

The example exercises version retrieval, error semantics,
typed outcomes, authority enforcement, protected resource
reading and native dynamic information.

The development example additionally validates borrowed
access, mutable projection, owned representation and
explicit cloning.

The development example also exercises semantic identity,
independent descriptor versions, native associations,
semantic ownership and a consumer-defined native type
with its own content validator.

The development example further exercises representation
comparison, exact and conditional native conversions,
explicit information loss acceptance and round-trip
conversion composition.

The development example additionally defines dynamic
contracts with named requirements, conditions and mandatory
properties. It composes borrowed contract facets and
demonstrates independent consumer-defined duration limits.

The development example also demonstrates scoped contribution
registration, exact lookup, collision rejection, removal,
availability reports, discovery and consumer-defined metadata.

It also demonstrates contract comparison, explicit and automatic resolution,
ambiguity, explicit preference and direct structural binding.
The invocation example demonstrates admission refusal, checked native
execution, resolved endpoint selection and explicit composition of
owned duration-conversion results.

Configure the example with UE_REQUIRED_VERSION set to the
required engine version.

Set UE_SDK_CONFIG_DIR to the directory containing the
installed UniversalEngineConfig.cmake file to restrict
package discovery to the designated installation.

For example:

```shell
cmake -S consumer-source -B consumer-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DUE_REQUIRED_VERSION=1.3.0 \
    -DUE_SDK_CONFIG_DIR=/path/to/sdk/lib/cmake/UniversalEngine

cmake --build consumer-build
```

Adapt the paths, exact version, toolchain and build configuration to the
actual SDK installation.

The library installation directory may differ from lib.

Run the compiled ue-sdk-consumer application from its build
directory, where its input fixture is generated.


## Guided learning path

### Prepare a disposable consumer

Start with the minimal external application above. It needs a compatible
C++ toolchain and the core package; the included example additionally
requires CMake's Threads package. Locate the exact SDK version and package
directory using [Distribution Compatibility](distribution-compatibility.md).

Copy the entire installed `examples/sdk-consumer` directory from the SDK
data directory into a writable directory called `consumer-source`.
Keep the installed archive unchanged. Configure a separate
`consumer-build` directory using the command under Included Example.
Use a fresh build directory when changing the compiler, architecture,
configuration or SDK version.

With the single-configuration Ninja generator in that command, build
an individual example using `cmake --build consumer-build --target TARGET`.
Replace TARGET with the target name below. Run the executable from the
consumer build directory, appending the .exe suffix on Windows.
The configure step generates the two disposable file fixtures for the
main consumer; do not replace them with sensitive files.

### From typed values to recursive composition

Follow the examples in order. Each later example is a separate
executable, not a required modification of the preceding project.
Inspect the named sources and associated fixtures in the copied project
alongside the linked mechanism guides.

| Step | Build target / primary source | Concepts and successful observation |
| --- | --- | --- |
| 1. Foundations | ue-sdk-consumer / Main.cpp | [Typed results](native-results.md), [dynamic contracts](dynamic-contracts.md), [authority](authority-enforcement.md); DynamicFoundation.cpp and ExecutionInteraction.cpp. Prints the exact linked engine version after its checks succeed. |
| 2. Structural graph | ue-composition-consumer / CompositionConsumer.cpp | [Composition contracts](composition-contracts.md); nodes, links and budgets. Composition contracts: OK |
| 3. Ordered execution | ue-sequence-consumer / SequenceConsumer.cpp | [Sequence composition](sequence-composition.md); arithmetic, ownership, optional inputs and fan-out. Sequence composition: OK |
| 4. Branches and repetition | ue-control-consumer / ControlConsumer.cpp | [Structured control](structured-control.md); bounded repetition, failed child and deadline. Structured control: OK |
| 5. Nested composition | ue-recursive-consumer / RecursiveConsumer.cpp | [Recursive composition](recursive-composition.md); nested calls, reusable plans, aggregate limits and original failure path. Recursive composition tests passed. |
| 6. Extension selection | ue-points-consumer / PointConsumer.cpp | [Custom extension points](custom-extension-points.md); registration, resolution and stale binding refusal. Custom extension point tests passed. |

For a modification exercise, work only in the copied sources. Follow
an existing negative check, identify the particular bound or authority
that rejects the operation, and compare it with its adjacent successful
case. Rebuild and run the same target after each change. Do not remove
the refusal check to make a failing exercise pass. Check the process
exit status as well as output.

The next examples demonstrate explicit extension-provided
[execution](extension-provided-execution.md) (ue-deferred-consumer),
[interaction](extension-provided-interaction.md) (ue-framed-consumer)
and [authority](extension-provided-authority.md) (ue-restrictive-consumer).
A separately compiled fixture is not evidence of confinement or permission
to trust arbitrary providers.

### Native extension lifecycle

First run ue-extension-discovery-consumer and
ue-extension-dependencies-consumer using the default configuration.
Review [discovery](extension-discovery.md) and
[dependency planning](extension-dependencies.md). Neither grants trust
nor executes a discovered provider.

For the independent C ABI fixtures, configure a separate consumer
build with `-DUE_BUILD_ABI_EXAMPLE=ON`, using a compatible C compiler
as well as the C++ toolchain. Build and run ue-abi-consumer and
ue-abi-negotiation-consumer. Read [Native C ABI](native-c-abi.md)
and [ABI Compatibility](abi-compatibility.md) before defining a producer.
Release producer-owned memory under its ABI contract.

For the lifecycle examples, also configure with
`-DUE_BUILD_NATIVE_LOADER_EXAMPLE=ON`. The loader examples require
Windows or Linux; on Linux they additionally require OpenSSL Crypto
development files. Use the CMake run targets rather than invoking
their executables directly: their scripts arrange the matching
producer artifacts and arguments.

| Order | Run target | Mechanism |
| --- | --- | --- |
| 1 | ue-native-loader-consumer-run | [Verify and load](native-extension-loading.md) |
| 2 | ue-native-activation-consumer-run | [Admit activation](extension-activation.md) |
| 3 | ue-native-publication-consumer-run | [Publish and consume](extension-publication.md) |
| 4 | ue-native-lifetime-consumer-run | [Quiesce and remove](extension-lifetime.md) |
| 5 | ue-extension-loading-consumer-run | [Select a loading provider](extension-provided-loading.md) |
| 6 | ue-native-replacement-consumer-run | [Replace an admitted generation](extension-replacement.md) |

Use the same CMake build-target command for each run target.
Creating a production producer requires its own compatible ABI
declarations, trusted issuance and host admission decisions.
Loading an arbitrary library is not a tutorial step.

### Boundary, isolation and distributed examples

| Configuration | Example targets and guidance |
| --- | --- |
| Default | ue-boundary-frame-consumer; [boundary representation](boundary-representation.md) |
| UE_BUILD_EXTERNAL_PROCESS_EXAMPLE=ON | ue-external-process-consumer-run, ue-local-transport-consumer-run, ue-external-session-consumer-run; [trusted process](external-process.md), [session](external-session.md) |
| Default | ue-isolation-consumer-run; [simulated admission](isolation-admission.md), not native containment |
| Default, qualified native environment | ue-windows-job-consumer-run, ue-linux-native-consumer-run, ue-resource-control-consumer-run; [Windows LPAC](windows-lpac.md), [Linux isolation](linux-native-isolation.md), [mediated resources](resource-control.md) |
| Default | ue-local-instance-consumer-run; [local instance](local-multi-instance.md) |
| UE_BUILD_REMOTE_EXAMPLE=ON | ue-remote-instance-consumer-run; [remote interaction](remote-distributed-interaction.md), compatible remote component and OpenSSL required |

The native isolation examples require their specific OS and runtime
conditions. Portable refusal paths are not proof of native enforcement.
The optional remote example is not necessary for the core application.
Do not substitute unsandboxed execution when isolation admission fails.
A successful fixture run is not evidence that an arbitrary application
has the same guarantees.

### Troubleshooting the consumer

| Symptom | Check or action |
| --- | --- |
| CMake cannot locate the package | Confirm the SDK component is installed, then point UE_SDK_CONFIG_DIR to the directory containing UniversalEngineConfig.cmake. |
| Exact version rejected | Read the package metadata; do not loosen exact selection to silence a mismatch. |
| Compiler or linker failure | Match the qualified compiler, standard library, architecture and build configuration; use a fresh build directory. |
| Target unavailable | Check its configure option, required compiler languages and platform prerequisites above. |
| Main consumer fails before printing the version | Run from its build directory and verify both generated fixture files exist. Inspect the diagnostic and exit status. |
| Loader or process run fails | Use the corresponding run target; check producer artifact integrity, host admission and platform requirements. |
| Linux native preparation reports `bootstrap.environment.identity` or `Operation not permitted` | The native profile requires a stable nonprivileged host and supported kernel protections. Check [Linux native isolation](linux-native-isolation.md) and its environment requirements. A privileged or restricted environment may refuse before subject execution. Do not elevate privileges, weaken the environment or substitute ordinary execution to pass this check. |
| Windows LPAC example run outside Windows | A portable strict-refusal result is expected; it does not demonstrate Windows native enforcement. Use a qualified Windows environment for native enforcement evidence. |
| Remote example cannot configure or establish a session | Check the selected `remote` component, OpenSSL development and runtime dependencies, numeric address, bounded deadline, explicit certificate trust and exact peer pin; see [remote interaction](remote-distributed-interaction.md). Do not downgrade trust or retry an indeterminate invocation. |

Record the exact SDK version and archive identity, platform, compiler
version, configure flags, target, process status and non-sensitive
diagnostic when reporting a failure. Never include credentials, private
resource contents or authorization tokens. See
[ABI Compatibility](abi-compatibility.md) and
[Distribution Compatibility](distribution-compatibility.md).

For conceptual orientation, read the [fundamental model](fundamental-model.md)
and [implementation architecture](implementation-architecture.md).
Distinguish the performance and qualification methodology in
[execution and interaction qualification](execution-interaction-qualification.md)
and [composition qualification](composition-recursive-qualification.md)
from mechanism guides. Repository contributors should read the
[coding standards](coding-standards.md) and the
[repository contributor instructions (online)](https://github.com/GProcess/universal-engine/blob/main/AGENTS.md).

## Relocation

The installed SDK is designed to be relocatable within
a compatible native environment.

Its exported CMake targets refer to installed components
rather than the original source or build directories.

Relocation does not imply portability across incompatible
systems, architectures or ABI environments.

## Authority

External native applications consuming the SDK act within
their own trust and authority boundaries.

GrantFileRead is contractually reserved for trusted issuance.

The host must approve resource acquisition according to its
applicable policy before granting access.

Protected invocation requires explicit trusted issuance, an applicable
borrowed scope and current authorization of each mapped effect.
The included example uses two independently acquired files and verifies
that grants for one do not authorize the other.

Native code executing inside the trusted host is not confined by the
SDK. Trusted process separation is not confinement either. For an
untrusted external executable, select an applicable native isolation
profile only when its required guarantees are established; otherwise
refuse execution. See [Windows LPAC](windows-lpac.md),
[Linux native isolation](linux-native-isolation.md) and
[isolation admission](isolation-admission.md).

## V1 Public Source Contract

The following inventory defines the approved public source contract
for 1.0.0. Preserve the supported semantics and public include paths.
The table identifies each public-facing C++
header, namespace and supported interface family. Public constructors,
members, overloads, template constraints, named constants, associated
types and policy/failure aggregates of those families form part of
their documented source contract. The declarations in those headers
and the existing mechanism-specific documentation define the exact
signatures and behavior; the table is a navigation and classification
inventory, not a replacement for them. The final column links each header
to the installed mechanism guide that defines its behavioral contract.
Consult the installed header for the exact declaration, including overloads,
constraints, attributes and associated types.

No whole subsystem is experimental simply because it is optional.
There is no blanket experimental exemption in this inventory. A future
experimental interface must be explicitly identified as such before
being offered under that status. Private members, implementation
helpers in detail namespaces, incidental transitive includes,
implementation-only macros, native handles not exposed by the public
API, generated build/test targets and internal representation/layout
are not independent public source contracts. Required detail headers
remain installed and continue to be qualified; installation or
visibility alone is not a support guarantee. Use the named public
header and interface, not a detail-qualified implementation name.

A public alias can expose an implementation type: the nine identity
aliases in Identity.hpp retain their public parsing, comparison,
validity and lvalue text-view contracts; CertificatePin and
STlsCredentials in RemoteEndpoint.hpp retain their public value and
credential member contracts. This does not freeze the spelling of
the underlying detail types or their private implementation. Any
incompatible change to supported usage is still a public contract
change. Do not remove required transitive implementation dependencies.

| Installed public C++ header | Public namespace | Supported interface family | Contract boundary | Detailed contract |
| --- | --- | --- | --- | --- |
| `ue/Version.hpp` | `ue` | SVersion, GetVersion, GetVersionString | Product version value and query; not a substitute for independent contract versioning. | [Version query](#public-interface) |
| `ue/abi/Compatibility.hpp` | `ue::abi` | SAbiVersion, AbiV1, EAbiFailurePhase, EAbiFailureReason, SAbiFailure, SAbiNegotiation, AbiNegotiationResult, IsKnownAbiVersion, ValidateAbiDescriptor, NegotiateAbi | Known explicit version negotiation; validate size and identity; no automatic conversion or binary compatibility inference. | [ABI negotiation](abi-compatibility.md) |
| `ue/authority/AuthorityGrant.hpp` | `ue::authority` | AuthorityGrant, AuthorityRevoker, SAuthorityRestrictions, SControlledAuthority, AuthorityScopeView, CheckAuthority | Explicit direct/controlled issuance, exact association, restrictions, delegation and revocation; borrowed scopes require live owners. | [Grant lifetime and revocation](delegation-restriction-revocation.md) |
| `ue/authority/EffectBindings.hpp` | `ue::authority` | EffectBindings, SEffectBinding, AuthorityRequirementView, EffectBindingSequenceView | Exact complete effect/requirement association; no authority substitution or execution. | [Protected effects](authority-enforcement.md) |
| `ue/authority/FileReadAccess.hpp` | `ue::authority` | FileReadAccess, GrantFileRead | Explicit host-acquired move-only file access; checked reads, lifetime and native error behavior. | [File access](initial-authority.md) |
| `ue/authority/ProtectedOperation.hpp` | `ue::authority` | ProtectedOperation | Owns native operation association and target; no callback execution without applicable mediation. | [Protected effects](authority-enforcement.md) |
| `ue/boundary/Frame.hpp` | `ue::boundary` | SFrameView, frame size/identity limits, InspectHeader, EncodedSize, MakeFrameView, DescribeFrame, EncodeFrame, DecodeFrame, CopyFrame, IsUtf8, ValidatePayload, EncodeUInt64, DecodeUInt64, PayloadValidator | Bounded frame structure and versioned representation identifiers; borrowed frame data versus owned copies; structural acceptance is not semantic validation. | [Framing and transport](boundary-representation.md) |
| `ue/boundary/FramedEndpoint.hpp` | `ue::boundary` | FramedEndpoint | Owned framed channel; bounded transfer, explicit refusal/closure on protocol failure, no effect replay. | [Framing and transport](boundary-representation.md) |
| `ue/boundary/LocalEndpoint.hpp` | `ue::boundary` | LocalEndpoint, SLocalTransferProgress | Native endpoint ownership, partial transfer progress, cancellation/deadline and closure; supported native platform only. | [Framing and transport](boundary-representation.md) |
| `ue/composition/CompositionDefinition.hpp` | `ue::composition` | CompositionDefinition, node/port/connection definitions, SCompositionLimits, EPortRole, NoNode | Owned graph names and resolved connections; borrowed exact facets must remain live; bounded structural checks do not execute or grant authority. | [Graph definition](composition-contracts.md) |
| `ue/composition/SequencePlan.hpp` | `ue::composition` | SequencePlan, SequenceOutputs, SequenceResult, step/endpoint/scope/policy/control/failure types | Explicit ordered binding and invocation, owned intermediates/outputs, authority per step; no implicit selection or rollback. | [Ordered execution](sequence-composition.md) |
| `ue/composition/ControlPlan.hpp` | `ue::composition` | ControlPlan, ControlOutputs, ControlResult, child/policy/scope/limit/phase/failure types | Explicit conditional and bounded repeated execution, current observations and owned outputs. | [Structured control](structured-control.md) |
| `ue/composition/RecursiveExecution.hpp` | `ue::composition` | RecursiveExecution, RecursiveOutputs, RecursiveResult, composed endpoint/graph/sequence/control/scope/policy/limit/failure types | Bounded recursive execution; explicit exact child contracts, scopes and effects, no hidden scheduler. | [Recursive execution](recursive-composition.md) |
| `ue/contract/ArgumentValidation.hpp` | `ue::contract` | SNamedArgument, ArgumentSequenceView, SArgumentValidationPolicy, CheckInputs, CheckOutputs, ValidateInputs, ValidateOutputs | Separate structural and content validation; borrowed live values, explicit validation policy. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contract/ContractCompatibility.hpp` | `ue::contract` | SContractComparison, CompareContracts | Directional compatibility with explicit guarantees; identity alone is insufficient. | [Comparison, resolution and binding](resolution-binding.md) |
| `ue/contract/ContractConditions.hpp` | `ue::contract` | ContractCondition, ContractConditions, EConditionPhase, EConditionStage, SConditionContext, ConditionOperation | Explicit phase/stage, live borrowed context and declared condition callbacks; no historical snapshot guarantee. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contract/ContractDeclarations.hpp` | `ue::contract` | ContractProperty, ContractDeclarations, declaration coverage, property kind/requirement/assessment and assessment operation types | Owns property declarations, borrows exact signature; effects, authority and guarantees distinct; completeness matters. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contract/ContractDescriptor.hpp` | `ue::contract` | ContractDescriptor | Versioned contract identity; no inferred compatibility from identity alone. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contract/ContractSignature.hpp` | `ue::contract` | ContractSignature | Owns ordered named input/output requirements; exact representation associations, live external owners. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contract/ContractView.hpp` | `ue::contract` | ContractView, SContractFacets | Optional borrowed composition of exact live facets; validity/association checks are not lifetime tracking. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contract/InformationRequirement.hpp` | `ue::contract` | InformationRequirement, EInformationPresence | Named exact native representation and required/optional presence. | [Contract facets and validation](dynamic-contracts.md) |
| `ue/contributions/ContributionBinding.hpp` | `ue::contributions` | ContributionBinding | Checked borrowed exact association; structural binding is not admission or execution. | [Comparison, resolution and binding](resolution-binding.md) |
| `ue/contributions/ContributionCatalog.hpp` | `ue::contributions` | ContributionCatalog, SContributionRegistration | Scoped explicit registration/removal, discovery and borrowed registration lifetime. | [Catalog and discovery](contribution-discovery.md) |
| `ue/contributions/ContributionDescriptor.hpp` | `ue::contributions` | ContributionDescriptor | Versioned contribution identity, kind and optional origin. | [Catalog and discovery](contribution-discovery.md) |
| `ue/contributions/ContributionQuery.hpp` | `ue::contributions` | SContributionQuery, EContributionAvailability | Explicit query and observed availability; no implicit global catalog. | [Catalog and discovery](contribution-discovery.md) |
| `ue/contributions/ContributionResolution.hpp` | `ue::contributions` | SResolutionRequirements, EResolutionEligibility, assessment/preference operations, AssessContribution, ResolveExplicit, ResolveAutomatic | Explicit compatibility, eligibility and preference, refusal of ambiguity; no implied authority. | [Comparison, resolution and binding](resolution-binding.md) |
| `ue/contributions/ContributionView.hpp` | `ue::contributions` | ContributionView | Borrowed description and optional exact contract, subject to owner lifetime. | [Catalog and discovery](contribution-discovery.md) |
| `ue/execution/ByteStream.hpp` | `ue::execution` | ByteStream | Explicit owned bounded byte stream, partial progress and end-of-stream semantics. | [Byte streams](streams.md) |
| `ue/execution/Cancellation.hpp` | `ue::execution` | CancellationSource, CancellationAcknowledgement | Cooperative cancellation request/acknowledgement; not forced termination. | [Cancellation and deadlines](cancellation-temporal-semantics.md) |
| `ue/execution/Completion.hpp` | `ue::execution` | CCompletionPayload, TCompletionChannel, TCompletionProducer, TCompletionObserver | Move-only producer/observer, single completion and payload lifetime; defined abandoned/consumed outcomes. | [Completion channel](asynchronous-completion.md) |
| `ue/execution/ConditionWait.hpp` | `ue::execution` | CConditionPredicate, WaitForCondition | Predicate-based waiting under documented synchronization, monotonic deadline and cancellation. | [Workers and waiting](concurrent-execution.md) |
| `ue/execution/EventSource.hpp` | `ue::execution` | CEventPayload, TEventSource | Bounded explicit observation and consumption; no implicit global event loop. | [Events](events.md) |
| `ue/execution/ExecutionContextView.hpp` | `ue::execution` | ExecutionContextView | Borrowed execution context with explicit cancellation, temporal and authority inputs; no ambient authority. | [Borrowed execution context](execution-context.md) |
| `ue/execution/ExecutionLifecycle.hpp` | `ue::execution` | EExecutionState, ExecutionLifecycle | Explicit permitted lifecycle transitions and state/error semantics. | [Lifecycle state](execution-lifecycle.md) |
| `ue/execution/ExecutionWorker.hpp` | `ue::execution` | CExecutionCallable, ExecutionWorker | Owned cooperative worker, stop/join and captured callable lifetime; no arbitrary concurrent destruction. | [Workers and waiting](concurrent-execution.md) |
| `ue/execution/FlowControl.hpp` | `ue::execution` | EObservedOutcome, EObservedEffects, SInteractionObservation, ETransferStop, STransferProgress, TWaitingMessageChannel, TWaitingEventSource, WaitingByteStream | Observed outcome/effect distinctions; bounded waits and transfer progress, explicit synchronization. | [Waiting and progress](flow-control.md) |
| `ue/execution/MessageChannel.hpp` | `ue::execution` | CMessagePayload, TMessageChannel | Bounded owned messages; explicit send/receive/close and consumption semantics. | [Messages](messages.md) |
| `ue/execution/Temporal.hpp` | `ue::execution` | MonotonicClock, MonotonicDuration, Deadline, OptionalDeadline, MakeDeadline, IsExpired | Monotonic time, checked deadline construction and explicit expiration. | [Cancellation and deadlines](cancellation-temporal-semantics.md) |
| `ue/extension/Activation.hpp` | `ue::extension` | ActivationCoordinator, activation state/reason/cleanup/failure/policy/authorization types | Explicit admitted activation and cleanup; native code may execute, no implicit authority. | [Activation](extension-activation.md#activationhpp) |
| `ue/extension/Dependencies.hpp` | `ue::extension` | DependencyPlan, dependency bounds/error/failure/resolved/omitted types | Bounded explicit versioned dependency selection; no automatic download, activation or repair. | [Dependency plan](extension-dependencies.md#dependencieshpp) |
| `ue/extension/ExtensionAuthority.hpp` | `ue::extension` | ExtensionAuthority, authority policy identity/version/limits, request/grant/selection/policy/fact/result types | Extension proposes restriction, trusted host mediates actual authority, no widening or bypass. | [Authority restriction](extension-provided-authority.md#extensionauthorityhpp) |
| `ue/extension/ExtensionExecution.hpp` | `ue::extension` | ExtensionExecution, DeferredSubmission, deferred identity/version and control/admission/policy/limit/fact/result types | Explicit deferred provider and target admission, bounded owned submission, no implicit effect replay. | [Deferred execution](extension-provided-execution.md#extensionexecutionhpp) |
| `ue/extension/ExtensionInteraction.hpp` | `ue::extension` | ExtensionInteraction, InteractionBytes, framing identity/version/limits, request/control/progress/policy/participant/result types | Explicit framed participant selection, bounded transfer and authorization; no implicit trusted codec. | [Framed interaction](extension-provided-interaction.md#extensioninteractionhpp) |
| `ue/extension/ExtensionLoading.hpp` | `ue::extension` | ExtensionLoading and loader request/policy/limit/result types, LoaderBytes | Selected extension-provided loading with trusted host acceptance and bounded artifact inputs; no implicit trust. | [Selected loading](extension-provided-loading.md#extensionloadinghpp) |
| `ue/extension/ExtensionPoints.hpp` | `ue::extension` | PointCatalog, PointHandle, PointBinding, SPointDefinition, SPointLimits, PointAdmissionOperation | Typed explicit extension point registration/binding/admission; handle and borrowed association lifetime. | [Extension points](custom-extension-points.md#extensionpointshpp) |
| `ue/extension/Metadata.hpp` | `ue::extension` | ExtensionMetadata, DiscoverExtension, CompareVersions, IsSha256Hex, metadata/version/dependency declarations and limits | Explicit declaration parsing, bounded identities and versions; metadata observation is not trust. | [Declarations and trust](extension-discovery.md#metadatahpp) |
| `ue/extension/NativeLifetime.hpp` | `ue::extension` | NativeLifetime, removal phase/reason/failure/receipt/policy and module disposition types | Quiescence and explicit removal, outstanding leases prevent release; distinguish logical removal from OS unload. | [Quiescence and retirement](extension-lifetime.md#nativelifetimehpp) |
| `ue/extension/NativeLoadTypes.hpp` | `ue::extension` | Native loading size/retention bounds, phase/reason/domain/failure/environment policy types | Preparation vs post-native-execution distinction, native diagnostic preservation and explicit environment admission. | [Native loading](native-extension-loading.md#nativeloadtypeshpp) |
| `ue/extension/NativeLoader.hpp` | `ue::extension` | NativeLoader, PreparedNativeArtifact, LoadedNativeModule | Move-only artifact/module ownership; exact verification and explicit load; no generic native handle escape. | [Native loading](native-extension-loading.md#nativeloaderhpp) |
| `ue/extension/NativePublication.hpp` | `ue::extension` | NativePublication, ContributionLease, NativeInvocationResult, publication/invocation failures and lease bound | Published contribution lifetime, explicit invocation and lease ownership; retain module while required. | [Publication and invocation](extension-publication.md#nativepublicationhpp) |
| `ue/extension/NativeReplacement.hpp` | `ue::extension` | NativeReplacement, replacement generation/phase/failure/preparation/admission/lease types | Explicit generations and admitted replacement, old lease behavior and no implicit unload. | [Replacement](extension-replacement.md#nativereplacementhpp) |
| `ue/extension/Trust.hpp` | `ue::extension` | TrustAssessment, ETrustDecision, ETrustReason, SHostEvidence, TrustPolicyOperation, STrustPolicy | Explicit host evidence and decision; approval does not grant loading or operational authority. | [Declarations and trust](extension-discovery.md#trusthpp) |
| `ue/foundation/Error.hpp` | `ue` | EErrorCode, make_error_code, std::is_error_code_enum specialization | Typed project and native error semantics; no inference that error values alone establish effects. | [Error identity](error-semantics.md) |
| `ue/foundation/Result.hpp` | `ue` | TResult | std::expected with std::error_code; typed value or explicit error. | [Result and ownership](native-results.md) |
| `ue/information/Compatibility.hpp` | `ue::information` | ECompatibility, SRepresentationComparison, VersionsEqual, CompareRepresentations | Explicit representation compatibility; no implicit conversion. | [Conversion and compatibility](conversion-compatibility.md) |
| `ue/information/ConversionChain.hpp` | `ue::information` | ConversionPathView, AssessConversionPath, ConvertChain | Borrowed explicit conversion path, required guarantees and owned intermediate values. | [Conversion and compatibility](conversion-compatibility.md) |
| `ue/information/ConversionDescriptor.hpp` | `ue::information` | ConversionDescriptor, EConversionPreservation, EConversionReversibility, SConversionGuarantees | Versioned conversion identity, explicit preservation/reversibility semantics. | [Conversion and compatibility](conversion-compatibility.md) |
| `ue/information/ConversionPolicy.hpp` | `ue::information` | SConversionPolicy | Explicit required conversion guarantees; no hidden loss acceptance. | [Conversion and compatibility](conversion-compatibility.md) |
| `ue/information/Descriptor.hpp` | `ue::information` | SemanticTypeDescriptor, RepresentationDescriptor | Versioned semantic/representation identities and exact descriptor association. | [Semantic identity](representation-extension.md) |
| `ue/information/Identity.hpp` | `ue::information` | SemanticTypeId, RepresentationId, ConversionId, ContractId, ContractPropertyId, ContributionId, ExtensionId, ContributionKindId, ExtensionPointId | Distinct typed canonical IDs; parse, value/comparison and lvalue text borrowing; no promise of internal template name. | [Semantic identity](representation-extension.md) |
| `ue/information/MutableValueView.hpp` | `ue::information` | MutableValueView | Non-owning typed mutable view; compatible native type and live owner required. | [Native representation and lifetime](dynamic-information.md) |
| `ue/information/NativeConversion.hpp` | `ue::information` | NativeConversion and guarantee assessment | Explicit exact associations, conditional assessment and checked conversion; no hidden conversion search. | [Conversion and compatibility](conversion-compatibility.md) |
| `ue/information/NativeRepresentation.hpp` | `ue::information` | NativeRepresentation | Exact native association and optional validation; RTTI and compatible native environment required. | [Native representation and lifetime](dynamic-information.md) |
| `ue/information/SemanticValue.hpp` | `ue::information` | SemanticValueView, SemanticValue | Borrowed/owned semantic value with exact representation association. | [Semantic identity](representation-extension.md) |
| `ue/information/Value.hpp` | `ue::information` | Value | Owned move-only native information with explicit optional clone; no implicit copy. | [Native representation and lifetime](dynamic-information.md) |
| `ue/information/ValueView.hpp` | `ue::information` | CNativeObject, ValueView | Read-only borrowed native data, checked type access and live owner precondition. | [Native representation and lifetime](dynamic-information.md) |
| `ue/instance/LocalInstance.hpp` | `ue::instance` | Identity, PairwiseSecret, SInstance, Publication, PublicationSize, NewInstance, EncodePublication, DecodePublication, LocalListener, Connect | Explicit local identity, publication and endpoint admission; not global discovery or unqualified trust. | [Local instances](local-multi-instance.md#localinstancehpp) |
| `ue/instance/LocalSession.hpp` | `ue::instance` | LocalSession, LocalProfileV1, local limits/policy/authorization/phase/outcome/failure/receipt types | Authenticated bounded local session, explicit policy and observed outcomes; serialized use and no replay. | [Local instances](local-multi-instance.md#localsessionhpp) |
| `ue/instance/RemoteEndpoint.hpp` | `ue::instance::remote` | RemoteEndpoint, RemoteListener, CertificatePin, STlsCredentials, EAddressFamily, SAddress | Optional Windows/Linux OpenSSL numeric endpoint, mutual certificate trust and exact pin; serialized owner/connection lifecycle. | [Remote sessions](remote-distributed-interaction.md#remoteendpointhpp) |
| `ue/instance/RemoteSession.hpp` | `ue::instance::remote` | RemoteSession, RemoteProfileV1, SRemoteIdentity, NewIdentity, remote policy/authorization/limits/failure/receipt types | Explicit authenticated remote identity/session, bounded requests and no automatic effect replay. | [Remote sessions](remote-distributed-interaction.md#remotesessionhpp) |
| `ue/invocation/Invocation.hpp` | `ue::invocation` | Invoke, InvocationResult, EInvocationPhase, SInvocationFailure, SInvocationPolicy, property assessment operation | Checked admission and native execution; owned outputs and phase-aware failures, no implicit authority. | [Checked invocation](dynamic-invocation.md#invocationhpp) |
| `ue/invocation/InvocationEndpoint.hpp` | `ue::invocation` | InvocationEndpoint, InvocationOperation, InvocationAdmissionOperation, FindInvocationEndpoint, CheckInvocationAdmission | Explicit borrowed executable association and admission; no implicit lookup outside supplied scope. | [Checked invocation](dynamic-invocation.md#invocationendpointhpp) |
| `ue/invocation/InvocationOutputs.hpp` | `ue::invocation` | InvocationOutputs, InvocationOutputWriter, InvocationOutputBuilder | Checked construction and owned named outputs; callback writer lifetime, not a persistent borrowing guarantee. | [Checked invocation](dynamic-invocation.md#invocationoutputshpp) |
| `ue/invocation/ProtectedInvocation.hpp` | `ue::invocation` | ProtectedInvocationEndpoint, ProtectedEffectAccess, InvokeProtected, protected operation/admission/assessment/policy types | Mediated exact effect and authority checks before native operation; current authorization, explicit refusal/observed effects. | [Mediated invocation](dynamic-invocation.md#protectedinvocationhpp) |
| `ue/isolation/Admission.hpp` | `ue::isolation` | SimulateAdmission, isolation subject/request/profile/capability/evidence/policy/limit/failure and resource/guarantee mask types | Simulation is not actual isolation; refuse missing protection; explicit policy and declared guarantees. | [Portable admission](isolation-admission.md#admissionhpp) |
| `ue/isolation/LinuxNative.hpp` | `ue::isolation` | RunLinuxNative, LinuxNativeProfileV1, Linux request/phase/policy/authorization/receipt/failure types | Linux native enforcement only under documented actual capabilities; refuse unavailable guarantees. | [Linux profile](linux-native-isolation.md#linuxnativehpp) |
| `ue/isolation/WindowsLpac.hpp` | `ue::isolation` | RunWindowsLpac, WindowsLpacProfileV1, Windows request/phase/policy/authorization/receipt/failure types | Windows LPAC enforcement under documented conditions; refuse unavailable guarantees. | [Windows LPAC](windows-lpac.md#windowslpachpp) |
| `ue/process/ExternalProcess.hpp` | `ue::process` | PreparedProcess, ExternalProcess, process specification/environment/policy/admission/transfer/exit/launch types | Explicit preparation/launch/transfer and owned process supervision; no automatic isolation. | [Trusted child process](external-process.md#externalprocesshpp) |
| `ue/process/ExternalProtocol.hpp` | `ue::process::interaction` | Protocol identity/version, message/profile/failure/description types, frame limits and encode/decode/validation operations | Bounded versioned process protocol; structural validation separate from trust and execution; wire stabilization in 087. | [External session](external-session.md#externalprotocolhpp) |
| `ue/process/ExternalSession.hpp` | `ue::process` | ExternalSession, session admission/policy/control/open/outcome/invocation result/failure types | Explicit admitted process session, checked association and bounded invocation; no retry after indeterminate effects. | [External session](external-session.md#externalsessionhpp) |
| `ue/resource/LinuxRead.hpp` | `ue::resource` | RunLinuxRead, LinuxReadProfileV1, Linux read request/policy/authorization/receipt/failure types | Linux mediated resource read and native isolation requirements, fail closed. | [Mediated read](resource-control.md#linuxreadhpp) |
| `ue/resource/ReadProtocol.hpp` | `ue::resource` | ReadProtocolV1, read limits, SReadIdentity, SReadRequest, SReadReplyView, request/reply encoders and decoders | Bounded versioned read protocol; borrowed reply view, structural checks; no authority conveyed by wire identity. | [Mediated read](resource-control.md#readprotocolhpp) |
| `ue/resource/ReadSession.hpp` | `ue::resource` | ReadSession, SReadLimits, SReadUsage, EReadOutcome, SReadFailure, SReadReceipt, SFileReadResult, CheckFileRead, PerformFileRead | Trusted host typed effect and exact operation; serialized synchronous use, bounded reservations, no replay on failure. | [Mediated read](resource-control.md#readsessionhpp) |
| `ue/resource/WindowsRead.hpp` | `ue::resource` | RunWindowsRead, WindowsReadProfileV1, Windows read request/policy/authorization/receipt/failure types | Windows mediated resource read and native isolation requirements, fail closed. | [Mediated read](resource-control.md#windowsreadhpp) |

The four dual-language C ABI include paths remain
`ue/abi/Activation.h`, `ue/abi/Contribution.h`,
`ue/abi/Extension.h` and `ue/abi/Lifetime.h`. Preserve the existing
C identifiers, status semantics and documented C11/C++23 use. See the
[C ABI entry-point reference](abi-compatibility.md#c-abi-entry-point-reference)
for the ten canonical exports, their interface-specific requirements and
links to the full binary and lifetime contracts.
Binary layout, calling conventions, negotiation and wire/schema
evolution receive their separate compatibility qualification.
Neither a C++ source contract nor a product version match promises
binary interchangeability across toolchains or runtime environments.

### Common contract rules

- Identity and version are explicit; matching names do not prove
  compatibility, authority or native association.
- Owned objects follow their documented copy/move/destruction rules.
  Borrowed views, references, spans, callbacks and exact associations
  require the referenced owners to remain alive and stable for the
  full applicable use. Refusal of certain temporary expressions
  cannot establish arbitrary pointer lifetime. Composition interface
  views borrow external facets; node and connection spans borrow the
  definition itself and cannot be taken from a temporary.
- Observe each operation's result, phase and effect state. An error
  after native execution may be indeterminate; do not infer rollback,
  replay safety or absence of effects. Do not grant authority from
  identifiers, descriptive metadata, compatibility or successful
  structural validation.
- Thread safety is only that explicitly provided by each contract.
  Preserve caller synchronization, serialized ownership and
  quiescence requirements; cancellation is cooperative. No implied
  general race freedom or concurrent destruction support.
- Optional platform adapters retain their documented requirements,
  dependencies, limits and fail-closed behavior; unsupported
  environments are not silently treated as protected. No platform
  or dependency expansion is promised by stabilization.
- The installed consumer surface is the UniversalEngine CONFIG
  package, ue::core and the explicitly requested remote component
  exposing ue::remote on its supported platform and dependency
  profile. Build-tree implementation targets and qualification
  fixtures are not consumer targets.

At and after 1.0.0, incompatible changes to declared public contracts
require a major release, compatible new functionality a minor release,
and compatible fixes a patch release. Source compatibility concerns
supported source usage, not rebuilding arbitrary invalid programs.
Preserve existing error, identity, lifetime, authority and threading
semantics. ExactVersion package selection remains unchanged; rebuild
and qualify against the selected compatible SDK and environment.
Versioned ABI, protocol and schema identities remain independently
meaningful. The [ABI and evolution policy](abi-compatibility.md#v1-compatibility-and-evolution-policy)
and its scoped qualification establish the current compatibility
baseline, not a new binary compatibility or release claim.

## Version and ABI Stability

The CMake package retains numeric ExactVersion compatibility and
additionally checks complete release identity. A prerelease requires
explicit UniversalEngine_REQUIRED_RELEASE_VERSION and a matching
numeric EXACT find_package request. Without explicit identity, a
prerelease is refused; stable SDKs reject a different explicitly
requested identity. UniversalEngine_RELEASE_VERSION reports the
complete identity of the selected SDK. CMake does not accept a
SemVer suffix directly in its numeric version argument.

To migrate from 1.2.0, extract 1.3.0 into a separate prefix. Point
`UE_SDK_CONFIG_DIR` at that installation, set `UE_REQUIRED_VERSION=1.3.0`
and rebuild in a fresh consumer build directory. For direct CMake use,
request `find_package(UniversalEngine 1.3.0 EXACT CONFIG REQUIRED)`.
A request for 1.2.0 or 1.3.0-rc.1 must fail against this SDK alone.

The V1 public source contract still applies. Private C++ layouts may
change, so rebuild all dependent objects with matching headers and
libraries. Keep the previous SDK and matching build together for rollback.
The optional operational host and the separate Applications archive are
independent of SDK selection. Neither is required to build a consumer.

Version matching does not replace ABI qualification.

The initial optional [C ABI](native-c-abi.md) is available separately
from the C++ API. Enable `UE_BUILD_ABI_EXAMPLE=ON` in the installed
example to compile a C11 shared producer and a C++23 consumer.
This example requires a C compiler; ordinary C++ SDK consumption does not.
No arbitrary extension loader or authority transfer is introduced.

The optional [ABI negotiation adapter](abi-compatibility.md) validates
known compatible responses from already approved native producers.
The installed ABI example also builds and runs a separate negotiation
consumer; no new native loader or mandatory core dependency is added.

[Extension discovery and trust](extension-discovery.md) accepts explicitly
selected declaration bytes and host-established observations, independent
of the optional C producer. Its installed C++ consumer does not load
any native extension. An approval is not a path loading permit.

[Extension dependency planning](extension-dependencies.md) resolves an
explicit host inventory into an owned prerequisites-first plan without
loading or activating extensions. Its installed example also exercises
schema 2 and exact trust association of dependency declarations.

[Native extension loading](native-extension-loading.md) is optional. Enable
`UE_BUILD_NATIVE_LOADER_EXAMPLE=ON` for its independent fixture and
consumer; Linux requires OpenSSL Crypto development files, Windows CNG.
Core-only consumers do not require these dependencies. Load only under
the documented trusted host environment and content-binding contract.

[Extension activation](extension-activation.md) is a separate optional host
adapter using the same native-loader example option. It adds no mandatory
core dependency and does not expose operational contributions.

[Native contribution publication and invocation](extension-publication.md)
uses the same optional native-loader example option. Build
`ue-native-publication-consumer-run` to exercise the independently compiled
C producer, M03 contracts and mediated authority using the installed SDK.

[Native extension lifetime and removal](extension-lifetime.md) uses the
same optional native-loader example option. Build
`ue-native-lifetime-consumer-run` to qualify the separate C lifecycle
interface, leases, quiescence, producer release and conditional OS
reference release from the installed SDK.

[Controlled native replacement](extension-replacement.md) uses the
same optional native-loader example option. Build
`ue-native-replacement-consumer-run` to qualify private preparation,
exact-generation leases, compatible cutover and deferred retirement
using independently compiled C producers and the installed SDK.

[Native extension and integration qualification](native-extension-integration-qualification.md)
extends the existing replacement consumer with parsed declarations, a real
selected dependency, native invocation with explicit authority, and reverse
retirement. The installed SDK target remains ue-native-replacement-consumer-run.

The optional [trusted external process example](external-process.md) is
independent of the native extension loader. Configure with
`-DUE_BUILD_EXTERNAL_PROCESS_EXAMPLE=ON` and build
`ue-external-process-consumer-run`. The child fixture is independently
compiled and does not link the engine. This trusted process example
does not support untrusted execution or establish confinement.

Boundary framing is exercised by `ue-boundary-frame-consumer`.
With `UE_BUILD_EXTERNAL_PROCESS_EXAMPLE=ON`, the
`ue-local-transport-consumer-run` target also exercises a separate
native fixture through the local transport. Windows local transport
consumers link `Advapi32`. See [boundary representation and local transport](boundary-representation.md).

The optional trusted external process example also provides
`ue-external-session-consumer-run`. Its independent executable producer
implements the documented [external session protocol](external-session.md)
without UE headers or linkage. The consumer exercises discovery, ordinary
and protected invocation, failure receipts, interruption and explicit cleanup.

The `ue-isolation-consumer-run` target qualifies the optional
[isolation admission contract](isolation-admission.md) with a simulated
backend. It does not launch a process or establish native confinement.

The optional [Windows LPAC profile](windows-lpac.md) is a separate native
contract in `ue/isolation/WindowsLpac.hpp`, with explicit selection and
provisioning. Windows consumers link `advapi32`, `bcrypt`, `userenv`
and `ole32` when calling it. It is not a substitute for the strict
portable profile. The independent installed SDK target
`ue-windows-job-consumer-run` exercises the supported native path on
Windows and portable refusal semantics on other platforms.

The optional [Linux native isolation profile](linux-native-isolation.md)
uses a distinct explicitly selected native contract and requires its
own documented runtime and host conditions. The [resource control
profiles](resource-control.md) add separately mediated read contracts.
Neither native profile establishes every strict portable guarantee.

For authenticated instance interaction, see [local multi-instance
interaction](local-multi-instance.md) and [remote distributed
interaction](remote-distributed-interaction.md). Remote consumers
request the CMake `remote` component explicitly for `ue::remote`;
core-only package discovery does not require OpenSSL. See the
[SDK distribution contract](sdk-distribution.md) for target dependencies.
