# Dynamic Foundation Qualification

> **Historical context:** This record documents M03 at its original qualification stage.
> Version statements, results and limitations below describe that historical stage, not the current release.
> For current status, see the [roadmap](roadmap.md).

## 1. Scope and status

M03 establishes trusted, synchronous native dynamic invocation
with explicit authority enforcement. Its target version is 0.2.0.

This record documents Task 040 development evidence against
base revision `57ccadfbe29b5fc1b1445d902c20cb2f291db4d6`.
The integrated development qualification succeeded at 0.1.0.
The development version is advanced to 0.2.0 for candidate
qualification. This is not a release record.

## 2. Composition

```mermaid
flowchart TD
    Input["Consumer-defined units"] --> Conversion["Explicit conversion"]
    Conversion --> Pairs["Owned pairs"]
    Catalog["Scoped contribution catalog"] --> Resolve["Explicit or policy-based resolution"]
    Resolve --> Bind["Direct structural binding"]
    Bind --> Invoke["Checked invocation"]
    Pairs --> Invoke
    Invoke --> Output["Validated owned named output"]
    Authority["Explicit authority scope"] --> Effect["Mediated protected effect"]
    Invoke --> Effect
    Effect --> Output
```

The shared example is implemented in
`examples/sdk-consumer/DynamicFoundation.cpp`.
It runs through `ue.dynamic_foundation` and the external
installed SDK consumer. The engine is not modified or
recompiled to integrate the consumer's own types and behaviors.

## 3. Qualification matrix

| Scenario | Operational evidence |
| --- | --- |
| Q-02 | Custom units and noncopyable pairs, semantic identities, native validation, exact associations and independent representations |
| Q-03 | Explicit conversion, structural refusals, invalid source, indivisible input, invalid target and cleanup |
| Q-05 | Contract comparison, rejected non-direct binding, explicit argument conversion and input/output validation |
| Q-06 | Registration, discovery, resolution, binding, endpoint selection and invocation |
| Q-07 | Two versioned implementations, explicit selection, supplied preference policy, ambiguity and availability |
| Q-08 | Two real file resources, exact scope, restricted delegation, expiry, ancestor revocation, alternatives and refused foreign effect |
| Q-09 | External C++ SDK consumer defining its own types, representations, converters and executable contributions |

## 4. Milestone exit criteria

| Criterion | Representative evidence |
| --- | --- |
| Dynamic information participates in compatible interactions | Q-02, Q-03, Q-05 |
| A custom representation is operational | Q-02, Q-09 |
| Compatible contributions are registered and discovered | Q-06, Q-09 |
| Multiple implementations satisfy one contract | Q-07 |
| Explicit and automatic resolution are demonstrated | Q-06, Q-07 |
| Invocation preserves applicable contract guarantees | Q-05, Q-06; argument, condition and output suites |
| Protected effects require valid authority | Q-08; protected invocation and resource suites |
| Delegation does not implicitly increase authority | Q-08; protected authority suite |
| Applicable revocation guarantees are enforced | Q-08; effect binding and protected authority suites |
| Incompatible contracts and invalid contributions are rejected | Q-05, Q-07; contract comparison, contribution and binding suites |

The focused and integrated execution evidence is recorded below.
All ten criteria and seven scenarios are locally qualified
within the documented scope. Section 9 records the integrated
regression and remaining release gates.

## 5. Authority and ownership

```mermaid
flowchart TD
    Root["Controlled root"] --> Branch["Restricted branch"]
    Branch --> Leaf["Leaf"]
    Root --> Sibling["Independent sibling"]
    Direct["Independent direct grant"] --> Resource["Exact protected operation"]
    Leaf --> Resource
    Sibling --> Resource
    Revoke["Ancestor revocation"] -.-> Branch
    Recheck["Recheck at effect"] --> Resource
```

The protected example reads successive bytes U, n and i from
the primary fixture and R from the secondary fixture. Denied
operations do not consume bytes. The behavior/native-call
counts are 5/3 and 1/1 respectively; owned output and conversion
payloads are destroyed exactly once in the tested scenarios.

The scope is borrowed and externally synchronized. Authority
does not imply hostile native-code confinement, rollback,
concurrent revocation or a persistent authority service.

The contribution descriptor factory constructs directly inside
the result using a private construction key. Validation remains
mandatory and moved-from origin semantics remain unchanged.
This addresses a reproduced GCC Release build diagnostic
without suppressing warnings. The precise compiler defect was
not established.

## 6. Performance evidence

The development-only benchmark uses separate operation and
driver translation units, Release builds, disabled IPO, seven
timing samples and distinct allocation instrumentation. Each
case validates every result and batch checksum. Setup, native
references, bound invocation and conversion are measured
separately. Protected timing uses a scalar operation with one
delegated grant, not filesystem I/O.

| Case | MSVC ns/op | GCC ns/op | Clang ns/op |
| --- | ---: | ---: | ---: |
| Metadata construction | 929.895 | 748.084 | 788.149 |
| Register and discover | 96.852 | 38.579 | 48.581 |
| Resolve bind find | 177.541 | 222.826 | 185.083 |
| Native scalar reference | 3.180 | 4.217 | 3.635 |
| Native callable owned output | 192.941 | 155.183 | 109.155 |
| Native conversion and owned output | 261.101 | 172.776 | 111.129 |
| Bound dynamic invocation | 362.567 | 436.737 | 316.975 |
| Adapt and invoke dynamic | 564.827 | 635.507 | 403.219 |
| Bound protected invocation | 746.954 | 642.339 | 458.813 |
| Adapt and invoke protected | 827.676 | 746.536 | 595.740 |

Values are local medians, not latency guarantees or compiler
rankings. Timing includes dispatch, checks and destruction.
The scalar reference does not provide equivalent ownership.

| Case | Allocations/op | MSVC bytes/op | GCC/Clang bytes/op |
| --- | ---: | ---: | ---: |
| Metadata construction | 12 | 432 | 379 |
| Register and discover | 2 | 96 | 96 |
| Resolve bind find | 0 | 0 | 0 |
| Native scalar reference | 0 | 0 | 0 |
| Owned native, dynamic or protected | 3 | 68 | 68 |
| Adapted native, dynamic or protected | 4 | 72 | 72 |

All 30 allocation series balanced tracked allocations and
deallocations. No additional tracked allocation was observed
for dynamic or protected mediation relative to the owned native
reference in these cases. Requested bytes are not resident
memory or total allocator overhead.

The 210 timing samples, 30 allocation series and three positive
instrumentation controls completed. Each non-scalar timing
sample uses 131072 iterations; scalar samples use 1048576.
Allocation series use 1000 iterations. No speculative
optimization is justified by these measurements.

Observed common benchmark sizes in bytes: units 4, pairs 4,
state 16, context 80, binding 64, endpoint 64, protected
endpoint 80 and outputs 48.

## 7. Contract audit and diagnostics

The 13 modified or new source files were reviewed. SHA-256
digests reconstructed from the source snapshot matched all
13 digests recorded before and after the instrumented run.
The seven modified existing files were also compared against
their original Git blobs. No unrelated changes were identified.

| Configuration | Executions | Instrumentation |
| --- | ---: | --- |
| MSVC 19.51 | 37/37 | ASan |
| GCC 16.2.1 | 37/37 | ASan, UBSan, leak detection |
| Clang 22.1.8 | 37/37 | ASan, UBSan, leak detection |

All 111 instrumented executions passed without reported
sanitizer diagnostics. Three separate Release allocation
failure tests passed, including 36 injected failures and
12 writer-intercepted failures. Allocation and object lifetime
counts balanced in the tested cases.

The earlier local functional qualification records 578
successful CTest executions, including 21 SDK consumptions.
The separate allocation failure tests bring ordinary
executions to 581. Earlier successful tests before the GCC
correction are historical evidence, not tests of corrected code.
Two GCC compilation failures and a benchmark journal-checking
script failure were diagnosed and corrected.

## 8. Reproduction

Configure the existing debug/release, gcc-debug/gcc-release and
clang-debug/clang-release presets with testing enabled, the app
enabled, benchmarks disabled and warnings treated as errors.
Build and run CTest for each configuration. The integrated
scenario also runs from the installed and relocated SDK.

For measurements configure Release with UE_BUILD_BENCHMARKS
enabled and IPO disabled. Build and run
`ue_run_dynamic_foundation_benchmarks` and
`ue_run_dynamic_foundation_allocation_benchmarks`.
Do not combine allocation tracking with sanitizer instrumentation.

Use separate RelWithDebInfo builds for ASan on MSVC and
ASan/UBSan with leak detection on GCC and Clang. Use the same
compiler runtime and required build configuration for consumers.

## 9. Integrated and release gates

```mermaid
flowchart TD
    Evidence["Functional, performance and instrumented evidence"] --> Regression["Full development regression"]
    Regression --> Distribution["Runtime, SDK and Complete validation"]
    Distribution --> Candidate["Advance development version"]
    Candidate --> Review["Candidate validation and pull request"]
    Review --> Main["Final integrated revision"]
    Main --> Release["Explicit release authorization"]
```

The integrated development gate at version 0.1.0 completed
successfully on the six regular and six optional configurations.

| Integrated qualification | Result |
| --- | ---: |
| Full regular CTest executions | 350/350 |
| Without-app CTest executions | 82/82 |
| Total integrated CTest executions | 432/432 |
| Installed SDK consumptions in CTest | 8/8 |
| Existing benchmark build targets | 57/57 |
| Distribution operations | 5/5 |
| Qualified local archives | 11/11 |
| SDK archive consumptions | 8/8 |
| Standalone archive scenarios | 24/24 |
| Audited source hashes preserved | 13/13 |

The local development distributions contained 5 Runtime files,
50 SDK files and 80 Complete files. Library-only distributions
contained 50 SDK files.

| Compiler | Runtime bytes | SDK bytes | Complete bytes |
| --- | ---: | ---: | ---: |
| MSVC | 32776 | 148098 | 379421 |
| GCC | 22776 | 61585 | 247779 |
| Clang | 21174 | 60489 | 245642 |

These archive sizes describe the pre-candidate development
qualification, not the final 0.2.0 release artifacts.
Earlier task records also retain the versions and measurements
of their respective qualification stages.

Version-specific candidate qualification, pull request review
and final integrated artifact comparison remain necessary
before any separately authorized publication.

Native static extension is not a dynamically loaded binary
plugin or a stable ABI. Asynchronous execution, C ABI
extensions, hostile-code confinement and distributed operation
remain outside this qualification.

## 10. Technical decisions

| ID | Decision |
| --- | --- |
| DQ-37-01 | Trace the ten exit criteria and seven scenarios to verifiable evidence. |
| DQ-37-02 | Reuse qualified evidence and correct only demonstrated gaps or defects. |
| DQ-37-03 | Demonstrate custom types, representations, explicit conversion, refusals and lifetime guarantees. |
| DQ-37-04 | Demonstrate contract validation and explicit composition; reject non-direct association. |
| DQ-37-05 | Demonstrate registration, discovery, resolution, binding, invocation and ambiguity refusal. |
| DQ-37-06 | Demonstrate restricted and revocable authority on real resources without unsupported protection claims. |
| DQ-37-07 | Qualify native static extension from an external installed SDK consumer. |
| DQ-37-08 | Use deterministic positive and negative integration tests with explicit oracles. |
| DQ-37-09 | Measure representative preparation and invocation costs against native references without speculative optimization. |
| DQ-37-10 | Audit boundaries and qualify applicable instrumentation, toolchains, SDKs and distributions. |
| DQ-37-11 | Document traceability, measurements, limits and artifact comparison in English with diagrams. |
| DQ-37-12 | Advance the development version only after qualification; require explicit merge and separate publication authorization. |

## 11. References

- [Dynamic Information and Representation (Task 031)](dynamic-information.md)
- [Semantic Types and Representation Extension (Task 032)](representation-extension.md)
- [Conversion and Compatibility (Task 033)](conversion-compatibility.md)
- [Dynamic Contracts (Task 034)](dynamic-contracts.md)
- [Contribution Registration and Discovery (Task 035)](contribution-discovery.md)
- [Resolution and Binding (Task 036)](resolution-binding.md)
- [Dynamic Invocation (Task 037)](dynamic-invocation.md)
- [Authority Enforcement (Task 038)](authority-enforcement.md)
- [Delegation, Restriction and Revocation (Task 039)](delegation-restriction-revocation.md)
- [SDK Integration](sdk-integration.md)
- [Implementation Architecture](implementation-architecture.md)
- [Roadmap](roadmap.md)
- [Native Foundation Qualification](native-foundation-qualification.md)
