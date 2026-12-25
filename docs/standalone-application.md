# First Standalone Application

## 1. Purpose

This document establishes the initial standalone application
implemented by Task 027.

**Running the application today.** With no arguments or `--version`,
the program prints its identity and version. Use `--help` for syntax
or `read <path>` to stream a file to standard output. See the
[command grammar and failure cases](initial-cli.md). Runtime and
Complete also include a user guide under `docs/user-guide.md`.

The lifecycle diagram, argument rejection, diagnostics, test inventory
and measurements below describe the original Task 027 executable.
Task 028 added the command parser and the Windows wide-character entry
point. The host still owns command selection and process outcomes.

The application demonstrates native consumption of the public
Universal Engine C++ interface through an independent executable.

It does not impose a mandatory application architecture on
other engine consumers.

## 2. Host Independence

The engine remains independent of its hosting environment.

Supported architectural forms include:

- Embedded library integration.
- Standalone applications.
- Foreground and background processes.
- System services.
- Graphical applications.
- Custom native hosts.
- Multiple independent engine environments.

Task 027 implements the initial standalone application.

Other hosting forms remain possible without requiring the
standalone executable.

```mermaid
flowchart TD
    Standalone["Standalone application"]
    Embedded["Embedded application"]
    Service["Future service"]
    Custom["Custom host"]

    Standalone --> Core["Public engine interface"]
    Embedded --> Core
    Service --> Core
    Custom --> Core

    Core --> Environment["Native operating environment"]
```

## 3. Application Responsibilities

| Responsibility | Owner |
| --- | --- |
| Fundamental primitives | Engine |
| Native behavior contracts | Engine |
| Authority mechanisms | Engine |
| Initial authority issuance | Trusted host |
| Process entry point | Application |
| Application assembly | Application |
| Command-line interpretation | Application |
| Process exit status | Application |
| Process-level failure handling | Application |

The engine must not depend on the standalone application.

The application consumes the public engine interface without
requiring access to private production headers.

## 4. Implementation Structure

The initial application entry point is implemented in:

`app/Main.cpp`

The application is built using the CMake target `ue_app`.

Its output name is `universal-engine`.

| Environment | Executable name |
| --- | --- |
| Windows | universal-engine.exe |
| Linux | universal-engine |

The application links against `ue::core`.

```mermaid
flowchart TD
    Process["Native process entry point"]
    Application["ue_app"]
    Interface["Public C++ interface"]
    Core["ue_core"]
    Environment["Native environment"]

    Process --> Application
    Application --> Interface
    Interface --> Core
    Core --> Environment
```

There is no reverse dependency from ue_core to ue_app.

No additional application framework is introduced.

## 5. Entry Point and Lifecycle

The application uses a standard C++ main function.

The initial execution lifecycle consists of:

- Process entry.
- Argument count validation.
- Native behavior invocation.
- Outcome handling.
- Resource cleanup through native lifetime mechanisms.
- Process termination.

The application does not introduce a mandatory global engine
instance, lifecycle manager, scheduler or event loop.

The initial application performs synchronous execution in its
calling thread.

Native resource lifetime mechanisms remain applicable.

```mermaid
flowchart TD
    Entry["Process entry"]
    Arguments{"Additional arguments?"}
    Version["GetVersion"]
    Output["Write identity and version"]
    Flush["Flush standard output"]
    Valid{"Output successful?"}
    Success["EXIT_SUCCESS"]
    Failure["EXIT_FAILURE"]
    Diagnostic["Report diagnostic"]

    Entry --> Arguments
    Arguments -->|Yes| Diagnostic
    Arguments -->|No| Version
    Version --> Output
    Output --> Flush
    Flush --> Valid
    Valid -->|Yes| Success
    Valid -->|No| Diagnostic
    Diagnostic --> Failure
```

The initial process lifecycle is not a general engine
execution lifecycle implementation.

## 6. Initial Behavior

Launching the application without additional arguments
displays the engine identity and version.

Representative output at the completion of Task 027:

```text
Universal Engine 0.0.1
```

The application obtains the version through:

```cpp
const auto version = ue::GetVersion();
```

The version is not independently duplicated in the
application implementation.

The version originates from the existing engine version
mechanism and the CMake project version.

The application terminates after displaying its identity.

## 7. Command-Line Boundary

Task 027 rejected every additional argument. The diagnostic below
applies to that implementation only.

Representative diagnostic:

```text
Error: command-line arguments are not supported.
```

Task 028 replaced this check with exact command and argument-count
validation. Its `read` command requests [file read access](initial-authority.md)
for the supplied path. A successful grant allows the application to
read the opened stream. It provides no filesystem confinement.

## 8. Process Outcome Semantics

The application distinguishes normal process outcomes from
failure diagnostics.

| Condition | Process outcome |
| --- | --- |
| Successful identity output | EXIT_SUCCESS |
| Unsupported arguments | EXIT_FAILURE |
| Detected standard output failure | EXIT_FAILURE |
| Intercepted standard exception | EXIT_FAILURE |
| Other intercepted C++ exception | EXIT_FAILURE |

Normal results are written to standard output.

Diagnostics are written to standard error.

Standard output is explicitly flushed before a successful
process result is returned.

The resulting stream state is checked after flushing.

Diagnostics are best-effort operations and may themselves
fail when the environment does not provide usable
standard error output.

## 9. Exception Boundary

The application catches standard C++ exceptions and other
interceptable C++ exceptions at its process entry point.

The initial diagnostics intentionally avoid exposing
arbitrary exception details.

The application terminates with a failure result after
handling an intercepted exception.

The exception boundary does not guarantee recovery from:

- Undefined behavior.
- Memory corruption.
- Hardware failures.
- Operating system termination.
- Non-interceptable runtime failures.
- Failures during initialization outside the entry point.

The application does not establish a general failure
containment or crash recovery mechanism.

## 10. Build Configurability

The application is controlled by the CMake option:

`UE_BUILD_APP`

The option is enabled by default.

It is independent of the existing BUILD_TESTING option.

| UE_BUILD_APP | BUILD_TESTING | Produced components |
| --- | --- | --- |
| ON | ON | Library, application and tests |
| ON | OFF | Library and application |
| OFF | ON | Library and applicable tests |
| OFF | OFF | Library only |

```mermaid
flowchart TD
    Configuration["CMake configuration"]
    Core["ue_core"]
    Application{"UE_BUILD_APP"}
    Testing{"BUILD_TESTING"}
    App["ue_app"]
    CoreTests["Core tests"]
    Both{"Application enabled?"}
    AppTests["Standalone process tests"]

    Configuration --> Core
    Configuration --> Application
    Configuration --> Testing

    Application -->|ON| App
    Testing -->|ON| CoreTests
    Testing -->|ON| Both
    Both -->|Yes| AppTests
```

The application is not required for embedded consumers.

The standalone process tests are registered only when
both application building and testing are enabled.

## 11. Process Integration Tests

The standalone test mechanism is implemented in:

`tests/StandaloneTests.cmake`

The tests launch the actual compiled executable using
the CMake execute_process mechanism.

The following scenarios are registered with CTest.

| Test | Responsibility |
| --- | --- |
| ue.standalone.identity | Successful identity and version output |
| ue.standalone.unsupported_arguments | Rejection of unsupported arguments |

Each scenario independently validates:

- Process exit result.
- Complete standard output.
- Complete standard error output.

The expected version is supplied from the CMake project
version.

The executable path is supplied using the CMake target
file generator expression.

Only CRLF and LF differences are normalized before
output comparison.

The tests expect numerical exit results of zero and one
for success and failure on the currently targeted
environments.

These numerical failure results are not universal C++
platform guarantees.

Each child process invocation has a ten-second test timeout.

This timeout is a test infrastructure protection, not
an application execution deadline contract.

## 12. Local Qualification

The six primary local configurations produced the
following results.

| Environment | Build | CTest |
| --- | --- | --- |
| Windows MSVC Debug | Passed | 8/8 |
| Windows MSVC Release | Passed | 8/8 |
| Linux GCC Debug | Passed | 8/8 |
| Linux GCC Release | Passed | 8/8 |
| Linux Clang Debug | Passed | 8/8 |
| Linux Clang Release | Passed | 8/8 |

The additional Release configurations produced the
following results.

| Environment | Application | Tests | Build | CTest |
| --- | --- | --- | --- | --- |
| Windows MSVC | ON | OFF | Passed | Not applicable |
| Windows MSVC | OFF | ON | Passed | 6/6 |
| Windows MSVC | OFF | OFF | Passed | Not applicable |
| Linux GCC | ON | OFF | Passed | Not applicable |
| Linux GCC | OFF | ON | Passed | 6/6 |
| Linux GCC | OFF | OFF | Passed | Not applicable |

The complete local validation produced:

- Twelve successful builds.
- Sixty successful CTest executions.
- Twelve successful standalone process test executions.
- Thirty-six successful process outcome comparisons.
- Successful application launches without test infrastructure.
- Successful library builds without the application.

All four combinations of application and test building
were exercised on Windows MSVC and Linux GCC.

The existing foundation, resource, behavior and authority
tests remained successful.

The initial tests do not independently exercise the
exception handlers or force standard output failure.

## 13. Executable Size Measurements

The following executable file sizes were measured locally.

All values are expressed in bytes.

| Compiler | Debug | Release |
| --- | ---: | ---: |
| MSVC | 66048 | 13824 |
| GCC | 52128 | 13552 |
| Clang | 32368 | 13560 |

The smallest measured executable is the GCC Release
configuration at 13552 bytes.

These measurements concern the executable files produced
by the current build configurations.

They do not include separate debug symbol files, shared
libraries, runtime dependencies or distribution metadata.

The measured Task 027 application invoked only the public engine
version mechanism.

Static library linking does not imply that every compiled
engine mechanism is included in the resulting executable.

These measurements therefore do not establish the size
of a complete engine distribution.

No process memory, startup latency or CPU consumption
guarantee is established by these measurements.

## 14. Implementation Characteristics

Task 027 introduces:

- One application entry point.
- One optional executable target.
- One process integration test script.
- Two standalone CTest scenarios.
- One application build option.
- No new third-party dependency.
- No new public engine header.
- No modification to existing engine implementations.
- No mandatory application singleton.
- No mandatory background service.
- No explicit worker thread or scheduler.

The initial application introduces no network interaction
or telemetry behavior.

Complete privacy and runtime dependency qualification
remain subject to subsequent implementation tasks.

## 15. Qualification Status

Task 027 provides additional evidence for:

- Q-01: Direct native invocation using C++ types.
- Q-26: Embedded library integration.
- Q-27: Standalone executable and CLI.

The standalone application is operational.

The independent application and library build
configurations are operational.

Task 028 added the [CLI](initial-cli.md), Task 029 established
[external SDK consumption](sdk-distribution.md) and Task 030 recorded
[native foundation qualification](native-foundation-qualification.md).
The application-disabled results above came from local validation
with the CI configuration in place at Task 027.

## 16. Technical Decisions

| ID | Decision |
| --- | --- |
| SA-24-01 | Preserve engine independence from any particular application or hosting form. |
| SA-24-02 | Introduce the ue_app executable target producing universal-engine. |
| SA-24-03 | Consume only public ue_core interfaces from the standalone application. |
| SA-24-04 | Assemble required mechanisms explicitly without imposing a global singleton. |
| SA-24-05 | Use the standard C++ entry point with platform adaptations when required. |
| SA-24-06 | Reuse native process lifecycle and RAII mechanisms without a premature lifecycle manager. |
| SA-24-07 | Handle operational failures and interceptable exceptions at the process boundary. |
| SA-24-08 | Use EXIT_SUCCESS and EXIT_FAILURE for initial process outcomes. |
| SA-24-09 | Separate normal results on standard output from diagnostics on standard error. |
| SA-24-10 | Display the actual engine identity and version without additional arguments and terminate normally. |
| SA-24-11 | Introduce command syntax and public file reading through the CLI during Task 028. |
| SA-24-12 | Introduce UE_BUILD_APP enabled by default and independent of BUILD_TESTING. |
| SA-24-13 | Mobilize only required resources without imposing a daemon, worker threads or permanent services. |
| SA-24-14 | Validate the actual process, its outputs, its outcomes and applicable build configurations. |

## 17. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
- [Typed Results and Native Contracts](native-results.md)
- [Native Resource and Lifetime Semantics](native-resources.md)
- [Native Behavior and Invocation](native-behavior.md)
- [Initial Authority and Protected Access](initial-authority.md)
