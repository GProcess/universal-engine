# Native Foundation Qualification

> **Historical context:** This record documents M02 at its original qualification stage.
> Version statements, results and limitations below describe that historical stage, not the current release.
> For current status, see the [roadmap](roadmap.md).

## 1. Purpose

Task 030 qualifies the initial native Universal Engine
foundation before the release of version 0.1.0.

Qualification is based on implemented behavior,
representative tests, native diagnostics and measured
resource consumption.

The measurements in this document were obtained from
development builds reporting version 0.0.1.

## 2. Qualification Architecture

```mermaid
flowchart TD
    Foundation["Native foundation"]
    Audit["Technical audit"]
    Performance["Performance and resources"]
    Security["Security diagnostics"]
    Isolation["Isolation feasibility"]
    Integrated["Integrated qualification"]
    Release["Controlled release"]

    Foundation --> Audit
    Foundation --> Performance
    Foundation --> Security
    Foundation --> Isolation

    Audit --> Integrated
    Performance --> Integrated
    Security --> Integrated
    Isolation --> Integrated

    Integrated --> Release
```

## 3. Technical Audit

| ID | Qualification improvement |
| --- | --- |
| AUD-01 | End-of-file behavior after exact buffer consumption |
| AUD-02 | Input failure after partial destination modification |
| AUD-03 | Authority transfer between distinct resources |
| AUD-04 | Replacement of valid authority by empty authority |
| AUD-05 | Neutralization of DESTDIR during qualification |
| AUD-06 | Copy-only installation and symbolic link rejection |

All six observations were addressed.

The targeted qualification passed nineteen CTest executions
across six native build configurations and one perturbed
installation environment.

Three GCC distribution profiles also passed qualification
with intentionally perturbed installation environment
variables.

No production C++ implementation change was required.

## 4. Development Instrumentation

| Target | Responsibility |
| --- | --- |
| ue_native_benchmarks | Native operation latency and throughput |
| ue_process_benchmarks | Process timing and memory accounting |
| ue_allocation_benchmarks | Observed allocations and object layouts |

Benchmarks are enabled through UE_BUILD_BENCHMARKS.

They are disabled by default and are not installed as
part of the standard distributions.

The independent isolation probe is located under
probes/isolation.

No new mandatory third-party engine dependency is
introduced by these qualification mechanisms.

## 5. Measurement Environment

| Property | Value |
| --- | --- |
| CPU | Intel Core i5-11400H |
| Physical cores | 6 |
| Logical processors | 12 |
| Windows accessible memory | 34068160512 bytes |
| WSL accessible memory | 16625381376 bytes |
| Linux distribution | Fedora Linux 44 under WSL2 |
| MSVC | 19.51.36260 |
| GCC | 16.2.1 |
| Clang | 22.1.8 |
| Build configuration | Release |
| MSVC optimization | /O2 |
| GCC and Clang optimization | -O3 |
| Fixture size | 67108864 bytes |
| Read buffer | 4096 bytes |

Interprocedural optimization was explicitly disabled in
the benchmark configurations.

The exported compilation commands were inspected.

## 6. Native Performance

Each benchmark performs a warm-up followed by seven
measured batches.

The reported latency is the median of the batch
durations divided by their operation counts.

### Primitive Latency

Values are expressed in nanoseconds per operation.

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| GetVersion | 0.729 | 0.747 | 0.765 |
| Error creation | 1.471 | 0.747 | 0.744 |
| Denied read | 3.633 | 4.511 | 5.492 |

These results describe optimized batched execution.

They include measurement-loop and validation work and
must not be interpreted as isolated hardware instruction
latencies.

### Resource Acquisition and Closure

Values are expressed in microseconds per operation.

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Native open/read/close | 51.224500 | 1.972854 | 2.035878 |
| Protected open/read/close | 55.186900 | 2.241753 | 2.057935 |

### Sequential Read Throughput

Values are expressed in MiB/s.

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Native read | 1624.283 | 7446.282 | 6663.268 |
| Protected read | 1596.209 | 7062.845 | 6370.840 |

These measurements use repeated reads with potentially
warm filesystem caches.

They do not measure physical storage throughput.

Differences between native and protected measurements
include variability and differences in validation work.

## 7. Process Measurements

The process benchmark executes the actual standalone
application as a separate child process.

```mermaid
flowchart TD
    Observer["Benchmark process"]
    Child["Universal Engine CLI"]
    Runtime["Native runtime and operating system"]
    Output["Null output device"]
    Counters["Process accounting"]

    Observer --> Child
    Child --> Runtime
    Child --> Output

    Runtime --> Counters
    Counters --> Observer
```

Each scenario contains fifteen measured executions
after one warm-up.

### Wall-clock Time

Values are median durations in milliseconds.

| Scenario | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Startup and version output | 10.726500 | 1.052290 | 1.108471 |
| Read 64 MiB | 63.243700 | 20.757570 | 14.108778 |

The measurements include process creation, application
execution and termination observation.

### Resident Memory

Values are median peak resident memory observations
expressed in bytes.

| Scenario | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Startup | 4780032 | 4194304 | 4194304 |
| Read 64 MiB | 4902912 | 4063232 | 4325376 |

Windows working set and Linux RSS are platform-specific
accounting metrics.

They include resident pages beyond the engine's own
private data.

The highest observed resident memory value was
4919296 bytes.

The Windows Job Object reported median peak process
commit of 929792 bytes for startup and 925696 bytes
for the read scenario.

No equivalent Linux commit measurement was collected.

### CPU Accounting

Values are median reported CPU durations in milliseconds.

| Scenario | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Startup | 15.625 | 0.983 | 0.000 |
| Read 64 MiB | 62.500 | 20.618 | 13.920 |

The observed Windows CPU counter granularity was
15.625 milliseconds.

Several Linux startup samples also reported zero.

Zero-valued observations do not demonstrate zero CPU
consumption.

These counters are insufficient for precise startup
CPU cost comparisons.

## 8. Binary Footprint

Values are expressed in bytes.

| Component | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Standalone executable | 45056 | 26816 | 21176 |
| Static library | 269950 | 16048 | 11136 |

Binary file sizes are distinct from resident memory
and installed distribution sizes.

Static library formats and embedded metadata may
differ between toolchains.

## 9. Allocation Observations

The allocation benchmark instruments ordinary global
C++ allocation and deallocation functions.

Instrumentation is restricted to the measuring thread
and the explicitly selected measurement scope.

Each toolchain passed a positive instrumentation
control involving two allocations and 96 requested bytes.

### Observed Allocations per Operation

| Operation | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Version retrieval | 0 | 0 | 0 |
| Error creation | 0 | 0 | 0 |
| Typed results | 0 | 0 | 0 |
| Denied read | 0 | 0 | 0 |
| Native read of 4 KiB | 0 | 1 | 1 |
| Protected read of 4 KiB | 0 | 1 | 1 |
| Native read of 64 MiB | 0 | 1 | 1 |
| Protected read of 64 MiB | 0 | 1 | 1 |

The measured GCC and Clang file operations each requested
8192 bytes through the instrumented allocation functions.

The number and size of observed allocations did not
increase between the two transfer sizes.

No additional allocation was observed for protected
access relative to the corresponding native operation.

The measurement does not cover every allocation mechanism.

In particular, runtime-internal allocations, direct C
allocations, aligned allocation paths and other threads
may not be observed.

The zero MSVC observations do not establish that its
native file streams never allocate.

## 10. Native Object Layouts

All values are expressed in bytes.

| Type | MSVC size | Linux size | Alignment |
| --- | ---: | ---: | ---: |
| SVersion | 12 | 12 | 4 |
| std::error_code | 16 | 16 | 8 |
| TResult of void | 24 | 24 | 8 |
| TResult of size_t | 24 | 24 | 8 |
| std::ifstream | 272 | 520 | 8 |
| FileReadAccess | 272 | 520 | 8 |
| TResult of FileReadAccess | 280 | 528 | 8 |

GCC and Clang produced identical measured layouts.

FileReadAccess introduces no observed object-size
increase over its contained native file stream.

These layouts are observations, not portable ABI
guarantees.

## 11. Instrumented Diagnostics

| Environment | Instrumentation | Tests | Duration |
| --- | --- | ---: | ---: |
| MSVC | ASan | 22/22 | 2.62 s |
| GCC | ASan, UBSan, LSan | 24/24 | 0.56 s |
| Clang | ASan, UBSan, LSan | 24/24 | 0.53 s |

All seventy instrumented test executions passed.

The independent SDK test was excluded because its
consumer does not inherit sanitizer linkage options.

Sanitizer runtime packages are development environment
requirements, not production engine dependencies.

Successful diagnostics do not establish the absence
of all memory errors or vulnerabilities.

## 12. Isolation Feasibility

### Windows

| Mechanism | Evidence |
| --- | --- |
| AppContainer | Successful SID derivation |
| Restricted Token | Successful restricted token creation |
| Process mitigations | Successful dynamic code policy query |
| Job Objects | Successful benchmark process accounting |

The observed process did not prohibit dynamic code.

No confined AppContainer process was launched.

No restricted token was used to execute a child process.

### Linux

The probe executed on kernel
6.6.87.2-microsoft-standard-WSL2.

| Mechanism | Evidence |
| --- | --- |
| Landlock | ABI 3 and successful file access restriction |
| no_new_privs | Successful activation |
| seccomp | ERRNO action availability |
| User namespace | Successful unprivileged creation |
| Combined namespaces | Successful unprivileged creation |
| cgroups v2 | Mounted filesystem and exposed controllers |

The combined namespace probe included user, mount,
PID, network, IPC and UTS namespaces.

The observed cgroup controllers were cpuset, cpu, io,
memory, hugetlb, pids and rdma.

Controller presence does not establish delegation.

### Landlock Experiment

```mermaid
flowchart TD
    Open["Acquire fixture descriptor"]
    Restrict["Apply Landlock restriction"]
    New["Attempt new acquisition"]
    Existing["Read existing descriptor"]
    Denied["EACCES"]
    Allowed["Successful read"]

    Open --> Restrict

    Restrict --> New
    Restrict --> Existing

    New --> Denied
    Existing --> Allowed
```

New fixture acquisition was denied with EACCES.

The previously acquired descriptor remained readable.

This demonstrates the distinction between restricting
future acquisition and revoking existing authority.

The restriction affected only the diagnostic process.

### Qualification Limits

The experiments establish preliminary feasibility.

They do not establish complete hostile-code isolation,
comprehensive syscall filtering, effective network
confinement or resource limit enforcement.

Observations from WSL must not be generalized to all
Linux environments.

Untrusted extension execution remains prohibited until
its required protections are effectively qualified.

## 13. Architecture Qualification Traceability

| Scenario | Evidence |
| --- | --- |
| Q-01 | Native typed invocation and representative behavior |
| Q-04 | Ownership, borrowing, lifetime and authority transfer |
| Q-26 | Independent installed and relocated SDK consumer |
| Q-27 | Standalone application and qualified CLI scenarios |

These scenarios constitute the initial M02 qualification
scope.

Partial evidence also exists for authority enforcement,
privacy, multiplatform operation and resource efficiency.

The complete qualification of Q-08, Q-11, Q-12,
Q-28, Q-29 and Q-30 remains subject to their assigned
milestones.

## 14. Measurement Limitations

The qualification establishes an initial baseline,
not universal performance guarantees.

Relevant limitations include:

- Optimized batched microbenchmark execution.
- Potential compiler elimination of redundant work.
- Warm filesystem caches.
- Fixed benchmark execution order.
- Platform-specific process creation and accounting.
- Background activity and processor frequency variation.
- Partial allocation instrumentation.
- Limited sample counts.

No production optimization is currently justified
solely by these measurements.

Future measurements should preserve comparable conditions
or explicitly document methodological changes.

## 15. Integrated Qualification

### Build and Test Qualification

| Environment | Tests | Duration |
| --- | ---: | ---: |
| MSVC Debug | 23/23 | 5.87 s |
| MSVC Release | 23/23 | 4.86 s |
| GCC Debug | 25/25 | 2.23 s |
| GCC Release | 25/25 | 2.01 s |
| Clang Debug | 25/25 | 2.55 s |
| Clang Release | 25/25 | 2.17 s |
| MSVC without application | 7/7 | 3.64 s |
| GCC without application | 7/7 | 1.53 s |
| Total | 160/160 | 24.86 s |

The integrated development qualification established:

- Twelve successful standard and optional build configurations.
- 160 successful ordinary CTest executions.
- Nine successfully built benchmark targets.
- Eleven qualified distribution archives.
- Eleven verified archive checksums.
- Twenty-four successful extracted CLI scenarios.
- Eight successful extracted SDK consumers.

### Distribution Footprint

The following archive sizes were measured before advancing
the project version to 0.1.0.

All values are expressed in bytes.

| Compiler | Runtime | SDK | Complete |
| --- | ---: | ---: | ---: |
| MSVC | 32686 | 81366 | 227803 |
| GCC | 22635 | 17370 | 132509 |
| Clang | 21076 | 16121 | 130368 |

The qualified distribution inventories contain:

| Profile | Files |
| --- | ---: |
| Runtime | 5 |
| SDK | 15 |
| Complete | 35 |

Development benchmarks and isolation probes are excluded
from the standard binary distributions.

### Milestone Exit Criteria

| Criterion | Development qualification evidence |
| --- | --- |
| External C++ integration | Installed and relocated SDK |
| Native behavior | Native invocation and protected file reading |
| Ownership and lifetime | Resource, behavior and authority tests |
| Protected effects | Trusted issuance and denied access tests |
| Standalone operation | Qualified CLI scenarios |
| Distributable artifacts | Verified Runtime, SDK and Complete archives |
| Tests and documentation | Integrated tests and qualification records |
| Performance references | Native, process and allocation measurements |

### Release Qualification

```mermaid
flowchart TD
    Development["Qualified development foundation"]
    Version["Advance project version"]
    Local["Local version and distribution validation"]
    Review["Pull request qualification"]
    Main["Final integrated source revision"]
    Artifacts["Qualified release artifacts"]
    Publication["Explicit release authorization"]

    Development --> Version
    Version --> Local
    Local --> Review
    Review --> Main
    Main --> Artifacts
    Artifacts --> Publication
```

Official release publication requires successful validation
of the new version and artifacts associated with the final
integrated source revision.

The qualification scope remains limited to the tested
environments and documented native contracts.

## 16. Technical Decisions

| ID | Decision |
| --- | --- |
| NQ-27-01 | Base qualification on implementation and verifiable evidence. |
| NQ-27-02 | Audit native code, contracts and infrastructure. |
| NQ-27-03 | Correct demonstrated defects proportionally. |
| NQ-27-04 | Distinguish complete qualification from partial evidence. |
| NQ-27-05 | Provide optional development-only benchmarks. |
| NQ-27-06 | Prefer standard and native measurement mechanisms. |
| NQ-27-07 | Measure primitives, complete operations and processes separately. |
| NQ-27-08 | Account for optimization and measurement overhead. |
| NQ-27-09 | Document reproducible measurement methodology. |
| NQ-27-10 | Distinguish object size, allocation, process memory and storage. |
| NQ-27-11 | Establish measured performance baselines. |
| NQ-27-12 | Audit authority enforcement and trust boundaries. |
| NQ-27-13 | Use applicable native diagnostic instrumentation. |
| NQ-27-14 | Investigate isolation feasibility before full implementation. |
| NQ-27-15 | Qualify supported environments and runtime requirements. |
| NQ-27-16 | Perform integrated engine and distribution validation. |
| NQ-27-17 | Maintain consistent documentation and visual evidence. |
| NQ-27-18 | Advance the version after milestone qualification. |
| NQ-27-19 | Verify artifacts against the qualified source revision. |
| NQ-27-20 | Perform controlled and explicitly authorized releases. |

## 17. References

- [Foundation Decisions](foundation-decisions.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Native Resources](native-resources.md)
- [Native Behavior](native-behavior.md)
- [Initial Authority](initial-authority.md)
- [SDK and Distribution Foundation](sdk-distribution.md)
- [Distribution Compatibility](distribution-compatibility.md)
