# Initial Command-Line Interface

## 1. Purpose

This document establishes the initial command-line interface
implemented by Task 028.

The CLI exposes representative native engine functionality
through the standalone application.

It demonstrates command interpretation, native argument
handling, controlled authority issuance, resource access,
progressive binary transfer and process outcome handling.

The CLI is not a mandatory engine interface.

## 2. Architectural Position

The standalone application consumes the public engine API.

The engine remains independent of command syntax,
terminal behavior and process-level interaction.

Alternative interfaces may use the same engine mechanisms
without depending on the CLI.

```mermaid
flowchart TD
    CLI["Command-line interface"]
    GUI["Future graphical interface"]
    API["Future programmatic interface"]
    Custom["Custom host"]

    CLI --> Core["Public engine interfaces"]
    GUI --> Core
    API --> Core
    Custom --> Core

    Core --> Native["Native operating environment"]
```

Task 028 extends the standalone application introduced
by Task 027.

The initial argument restrictions documented for Task 027
are superseded by the command grammar defined here.

## 3. Command Grammar

The initial supported invocations are:

```text
universal-engine
universal-engine --help
universal-engine --version
universal-engine read <path>
```

| Invocation | Behavior |
| --- | --- |
| No additional arguments | Display engine identity and version |
| --help | Display supported command syntax |
| --version | Display engine identity and version |
| read followed by one path | Transfer the acquired resource to stdout |

Command names are matched exactly and are case-sensitive.

Unknown commands are rejected.

Incorrect argument counts are rejected.

An empty file path is rejected.

No command chaining, implicit command execution, wildcard
expansion or dynamic command registration is implemented
by the application.

Argument interpretation performed by the calling shell
remains outside the application contract.

## 4. Implementation Structure

The CLI implementation is located in:

`app/Main.cpp`

The application retains the existing CMake target:

`ue_app`

Its output name remains:

`universal-engine`

The implementation uses private application functions.

| Function | Responsibility |
| --- | --- |
| Fail | Report a diagnostic and return failure |
| FinishOutput | Finalize and verify standard output |
| PrintVersion | Display the actual engine version |
| PrintHelp | Display supported command syntax |
| PrepareBinaryOutput | Configure native binary output when required |
| ReadFile | Acquire, read and release a resource |
| Run | Validate arguments and select behavior |
| main or wmain | Adapt the native process entry point |

No additional public engine interface is introduced.

No existing production engine implementation is modified.

## 5. Native Argument Representation

The application preserves the native argument
representation of each initially targeted environment.

| Environment | Entry point | Native character type |
| --- | --- | --- |
| Windows MSVC | wmain | wchar_t |
| Linux | main | char |

The common application logic uses the native character
type associated with std::filesystem::path.

Windows arguments are received through the wide-character
entry point.

Linux path arguments preserve their native byte sequences.

The application does not impose UTF-8 validity on
native Linux filesystem paths.

```mermaid
flowchart TD
    Windows["Windows wide arguments"]
    Linux["Linux native byte arguments"]
    Common["Common CLI logic"]
    Path["std::filesystem::path"]
    Grant["GrantFileRead"]

    Windows --> Common
    Linux --> Common

    Common --> Path
    Path --> Grant
```

This avoids unnecessary intermediate path conversions.

Other Windows toolchains and additional operating
environments require separate qualification.

Native path semantics, supported character sequences
and filesystem restrictions remain platform-dependent.

## 6. Command Selection

The initial CLI uses direct command selection.

The complete command shape is validated before
requesting protected resource access.

```mermaid
flowchart TD
    Entry["Native arguments"]
    Count{"Additional arguments?"}
    Command{"Recognized command?"}
    Valid{"Correct argument count?"}
    Select{"Selected behavior"}
    Version["PrintVersion"]
    Help["PrintHelp"]
    Read["ReadFile"]
    Failure["Diagnostic and failure"]

    Entry --> Count
    Count -->|No| Version
    Count -->|Yes| Command

    Command -->|No| Failure
    Command -->|Yes| Valid

    Valid -->|No| Failure
    Valid -->|Yes| Select

    Select -->|Version| Version
    Select -->|Help| Help
    Select -->|Read| Read
```

The application does not require a command registry,
general-purpose dispatcher or external CLI framework.

Additional selection mechanisms may be introduced
when dynamic contributions require them.

## 7. Initial Authority Model

The application acts as an approved native host.

It operates with the privileges available to the
calling process.

The initial host policy permits an explicit local read
request for the resource designated by the supplied path.

The designated resource is interpreted according to
actual operating system path resolution semantics.

The application does not request automatic privilege
elevation.

The application does not establish a separate user
authentication mechanism.

Authority issuance uses the public operation:

```cpp
ue::authority::GrantFileRead(path);
```

The application does not directly open an input stream
to bypass the engine authority mechanism.

All protected reads use the granted FileReadAccess object.

```mermaid
flowchart TD
    Request["Explicit local read request"]
    Validate["Validate command and path"]
    Prepare["Prepare output"]
    Grant["Trusted GrantFileRead"]
    Acquired{"Acquisition successful?"}
    Access["Held FileReadAccess"]
    Read["Protected read"]
    Failure["Diagnostic and failure"]

    Request --> Validate
    Validate -->|Valid| Prepare
    Validate -->|Invalid| Failure

    Prepare -->|Success| Grant
    Prepare -->|Failure| Failure

    Grant --> Acquired
    Acquired -->|Yes| Access
    Acquired -->|No| Failure

    Access --> Read
```

The trusted host model does not provide effective
isolation against hostile native code.

The issuance policy must not be exposed directly to
untrusted remote callers or untrusted extensions.

Regular-file-only access, directory confinement,
symbolic link restrictions and race-resistant path
confinement are not established by this increment.

## 8. Progressive Resource Transfer

The application acquires one FileReadAccess capability
for each valid read invocation.

The transfer uses a reusable 4096-byte buffer.

```cpp
constexpr std::size_t ReadBufferSize = 4096;

std::array<char, ReadBufferSize> buffer{};
```

The application repeatedly invokes the public read
operation using the same buffer.

Only the number of bytes returned by a successful
read is submitted to standard output.

A successful zero-byte read terminates the transfer.

```mermaid
flowchart TD
    Access["Granted FileReadAccess"]
    Read["Read into reusable buffer"]
    Result{"Read successful?"}
    End{"Zero bytes returned?"}
    Write["Write returned bytes"]
    Written{"Write successful?"}
    Close["Close held access"]
    Closed{"Closure successful?"}
    Flush["Finalize standard output"]
    Flushed{"Finalization successful?"}
    Success["EXIT_SUCCESS"]
    Failure["EXIT_FAILURE"]

    Access --> Read
    Read --> Result

    Result -->|No| Failure
    Result -->|Yes| End

    End -->|No| Write
    Write --> Written

    Written -->|Yes| Read
    Written -->|No| Failure

    End -->|Yes| Close
    Close --> Closed

    Closed -->|No| Failure
    Closed -->|Yes| Flush

    Flush --> Flushed
    Flushed -->|Yes| Success
    Flushed -->|No| Failure
```

The application does not load the complete resource
into memory.

The explicit transfer buffer has constant storage
requirements relative to the total transferred size.

Native streams, standard output buffering, filesystem
paths and runtime mechanisms may require additional
storage and allocations.

The buffer size is an initial implementation choice,
not a fundamental architectural limit.

## 9. Binary Output Semantics

The read command transfers data without interpretation.

It does not perform:

- Character encoding conversion.
- Newline normalization.
- Content classification.
- Header insertion.
- Separator insertion.
- Automatic trailing newline insertion.

The application uses fwrite to submit returned bytes
to standard output.

On Windows, standard output is placed into binary
mode before resource acquisition.

On Linux, no additional binary mode adaptation is
required.

The application uses the C standard output facilities
consistently for both textual and binary output.

Help and version output remain textual.

Binary transparency concerns the bytes submitted to
a compatible standard output destination.

The calling shell, terminal, pipeline consumer or
subsequent processing may impose different semantics.

Untrusted binary data may contain terminal control
sequences.

Redirect such data to an appropriate destination
rather than displaying it directly in a terminal.

Shell redirection may modify or truncate its target
before the application starts.

The application does not control shell redirection.

## 10. Resource Lifetime and Finalization

The read capability remains locally owned throughout
the transfer.

Successful completion requires successful explicit
closure and standard output finalization.

The application checks the reported closure outcome.

The application flushes standard output and verifies
its reported error state.

Early returns and intercepted exceptions use native
RAII resource cleanup.

Implicit cleanup does not expose an independent
resource closure result.

A successful flush does not establish durable storage
at the output destination.

No transaction, rollback or compensation guarantee
is provided.

## 11. Process Outcomes

The application retains the initial process outcome
semantics introduced by Task 027.

| Condition | Outcome |
| --- | --- |
| Successful command | EXIT_SUCCESS |
| Unknown command | EXIT_FAILURE |
| Incorrect argument count | EXIT_FAILURE |
| Empty path | EXIT_FAILURE |
| Binary output preparation failure | EXIT_FAILURE |
| Resource acquisition failure | EXIT_FAILURE |
| Detected resource read failure | EXIT_FAILURE |
| Detected output failure | EXIT_FAILURE |
| Reported resource closure failure | EXIT_FAILURE |
| Intercepted C++ exception | EXIT_FAILURE |

Normal results are directed to stdout.

Diagnostics are directed to stderr.

The initial diagnostics intentionally remain generic.

Native error details are not fully propagated through
the command-line interface.

Diagnostics are best-effort operations.

Previously transferred bytes may remain observable
when a later operation fails.

On Linux, broken pipelines may also terminate the
process through native SIGPIPE behavior.

The application does not override native signal
handling in this increment.

## 12. Execution and Resource Limits

The initial CLI performs synchronous execution.

No mandatory execution scheduler, worker thread,
background process or event loop is introduced.

No arbitrary maximum total resource size is imposed
by the application.

This does not guarantee completion for every resource.

Resource acquisition, reading and output may block.

Special resources may produce indefinite streams,
additional operating system effects or failures.

No general deadline, cancellation, resource exhaustion
protection or hostile-resource confinement is provided.

The application introduces no network communication
or telemetry mechanism.

The actual operating system resource selected by a
path may nevertheless involve external systems.

## 13. Build Configuration

The existing UE_BUILD_APP and BUILD_TESTING options
remain independent.

| UE_BUILD_APP | BUILD_TESTING | Produced components |
| --- | --- | --- |
| ON | ON | Library, application and tests |
| ON | OFF | Library and application |
| OFF | ON | Library and applicable tests |
| OFF | OFF | Library only |

The application consumes public engine headers.

The engine does not depend on the application.

No additional third-party dependency is introduced.

The existing CI job structure remains unchanged.

## 14. Test Architecture

The CLI tests extend:

`tests/StandaloneTests.cmake`

The tests launch the actual compiled application.

Textual scenarios validate the process exit result,
standard output and standard error.

Binary transfer scenarios redirect standard output
directly to an output file.

The transfer checks verify:

- Successful process termination.
- Absence of unexpected diagnostics.
- Equality of input and output file sizes.
- Equality of input and output SHA-256 digests.

```mermaid
flowchart TD
    Fixture["Input fixture"]
    Command["Actual CLI process"]
    Output["Output file"]
    InputHash["Input size and SHA-256"]
    OutputHash["Output size and SHA-256"]
    Compare{"Equal?"}
    Pass["Passed"]
    Fail["Failed"]

    Fixture --> Command
    Command --> Output

    Fixture --> InputHash
    Output --> OutputHash

    InputHash --> Compare
    OutputHash --> Compare

    Compare -->|Yes| Pass
    Compare -->|No| Fail
```

Binary fixtures include a copy of the compiled application
with additional control bytes.

The actual fixture files are compared without normalizing
their contents.

Fixture generation may produce different native newline
representations across platforms.

The large transfer fixture contains 16388 bytes.

This exercises multiple complete buffer reads and
a final partial buffer read.

The Linux output failure test redirects output to
/dev/full and verifies the reported failure.

The test infrastructure applies a ten-second child
process timeout.

This is not an application deadline guarantee.

## 15. Test Scenario Inventory

| Scenario | Windows MSVC | Linux |
| --- | --- | --- |
| identity | Yes | Yes |
| help | Yes | Yes |
| version | Yes | Yes |
| unsupported_arguments | Yes | Yes |
| missing_path | Yes | Yes |
| extra_path | Yes | Yes |
| empty_path | Yes | Yes |
| extra_help | Yes | Yes |
| extra_version | Yes | Yes |
| read_missing | Yes | Yes |
| read_empty | Yes | Yes |
| read_text | Yes | Yes |
| read_binary | Yes | Yes |
| read_large | Yes | Yes |
| read_space | Yes | Yes |
| read_unicode | Yes | Yes |
| read_native_bytes | No | Yes |
| read_output_failure | No | Yes |
| CLI scenario count | 16 | 18 |

The Unicode path scenario includes accented characters,
CJK characters and a supplementary Unicode character.

The native Linux path scenario includes a byte
sequence that is not valid UTF-8.

The tests preserve the two historical standalone test
names introduced by Task 027.

The invalid command tests establish observable rejection.

Absence of acquisition before command validation is
also established through implementation review, not
independent system-call instrumentation.

## 16. Local Qualification

The primary local configurations produced the
following results.

| Environment | Build | CTest | CTest time |
| --- | --- | --- | --- |
| Windows MSVC Debug | Passed | 22/22 | 2.04 s |
| Windows MSVC Release | Passed | 22/22 | 1.72 s |
| Linux GCC Debug | Passed | 24/24 | 0.57 s |
| Linux GCC Release | Passed | 24/24 | 0.42 s |
| Linux Clang Debug | Passed | 24/24 | 0.42 s |
| Linux Clang Release | Passed | 24/24 | 0.42 s |

Additional Release configurations:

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
- 152 successful CTest executions.
- 104 successful CLI scenario executions.
- 48 successful core test executions.
- 40 successful file transfer scenarios.
- Four successful Linux output failure scenarios.
- Successful application launches without testing.
- Successful library builds without the application.

All successful file transfer scenarios verified both
file size and SHA-256 digest equality.

The existing foundation, resource, behavior and
authority tests remained successful.

The CTest durations include test infrastructure and
process invocation overhead.

They are not application execution latency benchmarks.

## 17. Transfer Measurements

The following actual binary fixture sizes were
successfully transferred and verified.

| Environment | Transferred bytes |
| --- | ---: |
| Windows MSVC Debug | 825352 |
| Windows MSVC Release | 45064 |
| Linux GCC Debug | 500855 |
| Linux GCC Release | 26823 |
| Linux Clang Debug | 375831 |
| Linux Clang Release | 21183 |

Additional verified transfers:

| Fixture | Transferred bytes |
| --- | ---: |
| Empty file | 0 |
| Windows text fixture | 32 |
| Linux text fixture | 30 |
| Large fixture | 16388 |
| Space-containing path fixture | 21 |
| Unicode path fixture | 12 |
| Linux native-byte path fixture | 21 |

These measurements establish representative transfer
correctness.

They do not establish maximum supported file size,
transfer throughput or peak process memory.

## 18. Executable Size Measurements

All values are expressed in bytes.

| Compiler | Debug | Release |
| --- | ---: | ---: |
| MSVC | 825344 | 45056 |
| GCC | 500848 | 26816 |
| Clang | 375824 | 21176 |

Comparison with Task 027 Release executables:

| Compiler | Task 027 | Task 028 | Increase |
| --- | ---: | ---: | ---: |
| MSVC | 13824 | 45056 | 31232 |
| GCC | 13552 | 26816 | 13264 |
| Clang | 13560 | 21176 | 7616 |

The smallest measured CLI executable is the Clang
Release configuration at 21176 bytes.

Task 028 consumes additional public engine functionality
compared with the version-only application.

Individual contributions to the executable size
have not been independently measured.

The measurements exclude separate debug symbols,
external runtime dependencies and distribution metadata.

They do not establish the size of the complete
engine library or a complete distribution.

## 19. Qualification Status

Task 028 provides additional operational evidence for:

- Q-01: Direct native invocation using C++ types.
- Q-04: Owned resource and borrowed reference.
- Q-08: Authorization, delegation and revocation.
- Q-26: Embedded library integration.
- Q-27: Standalone executable and CLI.

The initial command-line interface is operational.

The application demonstrates native integration of
the version, result, resource, behavior and authority
mechanisms.

For the subsequent evidence, see the [SDK distribution](sdk-distribution.md)
introduced in Task 029 and the [native foundation qualification](native-foundation-qualification.md)
recorded in Task 030. The CLI measurements and test inventory above
belong to Task 028.

General delegation, issuer-controlled revocation,
effective hostile-code isolation and advanced execution
mechanisms remain outside this increment.

The following failure conditions have not been
independently forced by the CLI tests:

- Windows standard output failure.
- Windows binary output preparation failure.
- Native resource closure failure.
- Intercepted C++ exceptions.
- Mid-transfer input failure.
- Broken pipeline termination.

The existing core tests provide separate evidence
for native read failure handling.

## 20. Technical Decisions

| ID | Decision |
| --- | --- |
| CLI-25-01 | Preserve CLI independence from the engine and permit alternative interfaces. |
| CLI-25-02 | Introduce help, version and read commands while preserving the no-argument behavior. |
| CLI-25-03 | Reject unknown commands and incorrect argument counts before protected effects. |
| CLI-25-04 | Preserve native argument representations without unnecessary lossy conversion. |
| CLI-25-05 | Use wmain on Windows MSVC and main on Linux with shared command logic. |
| CLI-25-06 | Use std::filesystem::path without imposing a universal native path encoding. |
| CLI-25-07 | Establish the initial CLI as a trusted local host using available process privileges. |
| CLI-25-08 | Acquire explicitly designated resources through GrantFileRead after command validation. |
| CLI-25-09 | Perform protected reads exclusively through FileReadAccess. |
| CLI-25-10 | Do not request automatic privilege elevation. |
| CLI-25-11 | Use progressive transfer with an initial reusable 4096-byte buffer. |
| CLI-25-12 | Avoid complete resource buffering and arbitrary maximum total resource sizes. |
| CLI-25-13 | Preserve transferred bytes without conversion, headers or additional separators. |
| CLI-25-14 | Adapt standard output to binary mode when required by the platform. |
| CLI-25-15 | Stop on detected failure and acknowledge possible partial output effects. |
| CLI-25-16 | Verify resource closure and output finalization before reporting success. |
| CLI-25-17 | Use direct command selection without a premature dynamic registry or CLI framework. |
| CLI-25-18 | Qualify commands, rejections, native paths, binary transfers and applicable build configurations. |

## 21. References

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
- [First Standalone Application](standalone-application.md)
