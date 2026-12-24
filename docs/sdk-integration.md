# SDK Integration

## Overview

The Universal Engine native C++ SDK provides the public
headers, compiled static library and CMake package required
by compatible external applications.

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

Public C++ interfaces remain subject to evolution before
version 1.0.0.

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
The shared [execution and interaction qualification](https://github.com/GProcess/universal-engine/blob/main/docs/execution-interaction-qualification.md)
scenario also runs in the independent SDK consumer.

A compatible independent project can consume the installed
SDK through find_package.

```cmake
cmake_minimum_required(VERSION 3.25)

project(ExternalApplication LANGUAGES CXX)

find_package(UniversalEngine 0.4.0 EXACT CONFIG REQUIRED)

add_executable(external_app Main.cpp)

target_link_libraries(external_app PRIVATE
    ue::core
)
```

The example version must be replaced with the exact version
required by the consumer.

Specify the installation prefix using CMAKE_PREFIX_PATH.

Alternatively, set UniversalEngine_DIR to the directory
containing UniversalEngineConfig.cmake.

The imported target supplies the public include directories,
compiled library location and C++ language requirements.

## Public Interface

```cpp
#include <ue/Version.hpp>

int main()
{
    const auto version = ue::GetVersion();

    return version.Major == 0 ? 0 : 1;
}
```

The initial public SDK provides:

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

The information representation, dynamic contract and contribution headers are introduced
during development toward version 0.2.0.

They are not present in the original published 0.1.0 SDK.

Native dynamic information requires compatible C++ RTTI,
lifetime management and ABI environments.

See docs/dynamic-information.md in the source repository
or the Complete distribution for applicable contracts
and limitations.

See docs/representation-extension.md in the source
repository or the Complete distribution for semantic
identity, association, validation and lifetime contracts.

See docs/conversion-compatibility.md in the source
repository or the Complete distribution for compatibility,
conversion policies, conditional guarantees, composition
and applicable lifetime contracts.

See docs/dynamic-contracts.md in the source repository or
the Complete distribution for dynamic contract definitions,
validation, declarations, composition and lifetime requirements.

See docs/contribution-discovery.md in the source repository
or the Complete distribution for scoped registration,
discovery, reported availability and lifetime requirements.

See docs/resolution-binding.md in the source repository or the Complete
distribution for comparison, selection, policies, binding and lifetime limits.

See docs/dynamic-invocation.md in the source repository or the Complete
distribution for executable association, admission, owned outputs,
checked invocation, composition and lifetime requirements.

See docs/authority-enforcement.md in the source repository or the Complete
distribution for protected operations, held authority, effect mappings,
explicit composition, current enforcement and lifetime requirements.

See docs/delegation-restriction-revocation.md in the source repository or
the Complete distribution for controlled grants, separate revokers,
bounded delegation, expiry, current ancestry checks and synchronization
requirements.

Private implementation headers are not part of the SDK.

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
    -DUE_REQUIRED_VERSION=0.4.0 \
    -DUE_SDK_CONFIG_DIR=/path/to/sdk/lib/cmake/UniversalEngine

cmake --build consumer-build
```

Adapt the paths, toolchain and build configuration to the
actual SDK installation.

The library installation directory may differ from lib.

Run the compiled ue-sdk-consumer application from its build
directory, where its input fixture is generated.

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

The SDK does not provide effective isolation against hostile
native code.

## Version and ABI Stability

The initial CMake package uses the ExactVersion compatibility
policy.

Consumers should explicitly request the required version.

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
compiled and does not link the engine. No untrusted integration is supported.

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
