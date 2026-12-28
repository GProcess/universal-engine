# Task 099 — Interoperability preflight

The [approved M10 plan](m10-task-plan.md) was
[integrated](https://github.com/GProcess/universal-engine/pull/135#issuecomment-8148711455)
at `d0ddf7529a9fc7d84a310e2897e60a00629d7c80`,
tree `8383b3e76dd1c55d59956913378f4fd582722ad3`.
This preflight covers M10-E01 and defines comparison inputs for E10.
The choices below are recommendations for maintainer review. No new
implementation, dependency pin, product identity or publication is implied.

## Reuse and gaps

| Boundary | Existing guarantee | Required work |
| --- | --- | --- |
| [Information](../../docs/representation-extension.md) and [conversions](../../docs/conversion-compatibility.md) | Distinct semantic, representation and native identities. Explicit conversion paths and preservation policy. | Register exact associations for each accepted version. Check conditional guarantees against actual input. No guessed conversion or implicit loss. |
| [Frames](../../include/ue/boundary/Frame.hpp) | Borrowed payload views, optional owned copies, independently versioned identities, bytes, UTF-8 and big-endian uint64. | Validate semantics after structure. Own data across calls and process boundaries. Reacquire views after mutation or movement. |
| [Native contribution ABI](../../include/ue/abi/Contribution.h) | The existing invocation entries take and return a scalar. Leases and admission protect dispatch. | Negotiate an additive buffer path. Avoid cross-module allocation ownership, native layout transfer and partial output publication. |
| [External protocol](../../include/ue/process/ExternalProtocol.hpp) | Fixed messages, 32 KiB body limit, 128-byte scalar frame scratch, 64 catalog entries. | Define an independent versioned exchange for variable payloads. Validate lengths and identity before allocation. The outer cap is not available payload space. |
| [Trusted child bootstrap](../../docs/boundary-representation.md#trusted-child-bootstrap) | Endpoint transfer requires independent authorization. Windows passes an overlapped pipe handle. Linux maps a nonblocking socket to descriptor 3. | Test both platform adapters independently, including short transfers, cancellation and ownership. Do not substitute stdin or a shell. |
| [Request](../../app/host/Request.hpp), [plans](../../app/host/CompositionPlan.hpp) and [results](../../app/host/Commands.cpp) | Scalar input, scalar predicates and a 4096-byte result buffer. Requests use the 16 KiB document cap. Plans have separate 64 KiB, 128-node and 512-leaf invocation limits. | Keep scalar schemas intact. Specify explicit new envelopes, bounded live storage and cumulative work across reuse, loops and fan-out. |
| [Composition](../../docs/composition-contracts.md) and [authority](../../docs/extension-publication.md) | Existing selection, binding, invocation and effect checks. | Preserve one deadline, authorization at each boundary, outcome certainty and explicit cleanup. No additional permission derives from successful decoding. |

A plain frame has 12 header bytes plus 28 metadata bytes and two
variable-length IDs. The 1 MiB default framing body limit cannot be
substituted for the narrower external protocol, request or result limits.
The [host configuration](../../app/host/Configuration.hpp) limits depth
to 4 and events to 256. Do not assume that a 128-row inline JSON array
fits those limits even if its byte length fits.

## Proposed first workload

```mermaid
flowchart TD
    A["Selected bytes"] --> B["Native UTF-8 validation"]
    B --> C{"Selected application"}
    C --> D["External measurement parser"]
    C --> E["External log parser"]
    D --> F["Bounded key and count records"]
    E --> F
    F --> G["WebAssembly checked grouping"]
    G --> H["Host validates and returns totals"]
```

- **Measurements.** Use integer readings in a common unit per input.
  Two readings of 12 and 8 for A and one of 3 for B must produce
  A = 20 and B = 3. Refuse mixed units, malformed input or overflow.
- **Logs.** Reduce two warning events and one error to severity counts
  of 2 and 1. Discard message text before aggregation. Keep diagnostics
  free of raw messages and refuse unsupported severities.
- **Shared behavior.** One checked grouping operation serves both
  applications. Check expected outputs with independent fixtures, including
  reordered rows, empty input under its declared policy, repeated keys,
  maximum values, invalid UTF-8 and failure before the next stage.
  Equal physical layouts do not establish equal business semantics.
  Explicit mappings must justify reuse. No automatic replay on failure.

The applications are local and effect-free within the engine contract.
Observe forbidden effect absence independently, including a denied
protected operation. Retain the protected capacity journey as a regression
control. Do not grant the new producers a receipt target.

## Candidate comparison

| Candidate | Platform and maintenance | Deployment and verification cost |
| --- | --- | --- |
| Rust producer | [Tier 1 with host tools](https://doc.rust-lang.org/rustc/platform-support.html) for x86_64-pc-windows-msvc and x86_64-unknown-linux-gnu. [Rust licensing](https://github.com/rust-lang/rust#license) is primarily MIT and Apache-2.0 with additional notices. | Separate executable, no UE headers. A single pinned Rust toolchain can also build a Rust worker and a [wasm32-unknown-unknown guest](https://doc.rust-lang.org/rustc/platform-support/wasm32-unknown-unknown.html). Test the Tier 2 guest and actual import list separately. Audit platform I/O bindings and runtime imports. |
| Go producer | [Windows and Linux amd64](https://go.dev/doc/install/source), [BSD-style terms](https://go.dev/LICENSE). | Independent protocol implementation is possible. Account for the [Go runtime and collector](https://go.dev/doc/gc-guide), handle transfer and an additional toolchain if the worker remains Rust. |
| Wasmi | [Interpreter with fuel metering](https://github.com/wasmi-labs/wasmi), MIT or Apache-2.0. [Store limits](https://docs.rs/wasmi/latest/wasmi/struct.StoreLimitsBuilder.html) must be configured and attached explicitly. | Candidate for short on-demand batches without native code generation. Test throughput, feature support, peak memory and update cadence. No footprint advantage assumed. |
| Wasmtime | [Windows and Linux support](https://docs.wasmtime.dev/stability-platform-support.html), [LTS policy](https://docs.wasmtime.dev/stability-release.html), [Apache-2.0 with LLVM exceptions](https://github.com/bytecodealliance/wasmtime/blob/main/LICENSE). | Alternative when sustained execution or a defined LTS line matters. Compare compilation, startup, binary size and the selected backend under the same module and limits. |

These upstream references inform selection only. Neither candidate pair
has been built or qualified here. Before adoption pin versions, dependency
closure and source checksums, review licenses and notices, assess
maintenance and security updates, and reproduce clean builds on both
platforms. Require a lockfile and controlled inputs for Cargo builds.
Keep tools and runtimes optional and out of the default CLI and core SDK.

## Trust boundaries and failure tests

- Treat input data and plans as untrusted. Check declared sizes before
  reserve, bound decoded expansion and checked arithmetic, reject duplicate
  fields and incompatible versions. Test malformed, truncated and excessive
  input with independent producer entry counters.
- Admit only approved native code, external producers, worker and module
  bytes under a verified deployment. Recheck identity, dependencies, leases
  and live permissions. Protect Windows handle and Linux descriptor transfer.
  Test replacement, revoked authority and missing approvals.
- Use an explicit module profile. Deny imports and WASI for this workload.
  Bound module size, compilation or translation work, linear memory, tables,
  stack, result size and execution fuel. A linear memory cap does not cover
  host allocations. Fuel does not bound process launch or cleanup time.
  Test limits, traps, cancellation, worker failure and no fallback.
- Process separation alone does not establish confinement. Unsupported
  untrusted execution must be refused. Validate output before publication,
  contain diagnostics and distinguish confirmed failure from indeterminate
  outcomes. Observe release of handles and children on every path.

## Resource evidence and proposed limits

Use the [exact 1.1.0 evidence](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148292361)
for existing workloads. Installed composition median wall times were
4.761 ms for GCC, 3.541 ms for Clang and 30.256 ms for MSVC. The host
added seven tracked C++ allocations for each measured invocation or
capacity workload. These are historical scalar observations under the
recorded conditions. They do not predict record processing costs.

New reference measurement using the published Linux x64 GCC SDK
(SHA-256 `8e4e86ec88426834cc80592528aa1f1aac4818fb980092b03279a0a96d786f3d`).
Compiled an isolated caller with GCC 14.2, C++23, -O2, -DNDEBUG,
-fno-lto, -Wall -Wextra -Wpedantic -Werror. Linked the installed static
library and checked 1.1.0. No production code change.

| Payload B | Bytes frame B | UTF-8 frame B | Bytes median ns | UTF-8 median ns |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 69 | 68 | 115 | 108 |
| 256 | 325 | 324 | 186 | 417 |
| 4096 | 4165 | 4164 | 1343 | 5118 |
| 8192 | 8261 | 8260 | 2661 | 10657 |

Each path used semantic ID `sample.input`, version 1.0.0, repeated byte
0x41 and the corresponding reserved representation at 1.0.0. Per size,
alternate bytes and UTF-8 order across 16 batches of 4096 operations.
Exclude the first batch per path and take the median steady-clock time
per operation. Each operation encodes into an exact preallocated buffer
under a 32768-byte body cap, decodes, validates the association and
compares all payload bytes. Outside timing, a final 0xff byte was accepted
as opaque data and refused as UTF-8 for each nonempty size. This measures
in-memory framing and validation only, with ASCII text on a shared machine.
There was no child launch, record adapter, Wasm execution or I/O in the loop.

For 106, compare identical inputs and verified results with a direct
reference, each route separately and the saved mixed plan. Isolate
setup, transport, execution and cleanup. Use separate timing and allocation
runs with positive controls, Release without IPO, alternating order and
at least 15 paired process samples after the first observation. Report CPU,
wall time, copies, allocations, resident memory, private commit where
available, child costs, idle work, installed sizes and archive deltas.
Repeat on the supported Windows and Linux profiles. Investigate unexpected
costs before setting regression thresholds.

## Decisions for review

| ID | A · recommendation | B · alternative and cost |
| --- | --- | --- |
| IP-099-01 | Use the two parsers and one shared checked grouping operation above. Both applications exercise the three routes. | Use separate domain aggregators and share only validation. This allows different arithmetic but proves less domain-independent reuse. |
| IP-099-02 | Rust for the independent external producer, with no C++ linkage. | Go for the producer, with the additional runtime and build considerations above. |
| IP-099-03 | Evaluate Wasmi first for bounded on-demand work. | Evaluate Wasmtime first for its LTS policy and compiled execution option. |
| IP-099-04 | Use a separate trusted, on-demand worker for the approved module, without guest imports. Measure the extra launch. | Embed the optional runtime in the approved host process without guest imports. Avoid one launch but share failure and memory exposure. |
| IP-099-05 | Start trials at 8 KiB per decoded value, up to 128 records and 32 UTF-8 bytes per key, subject to all limits together. | Start at 4 KiB, 64 records and 32 bytes per key. Less space for data and less validation work. |
| IP-099-06 | Carry one bounded value per call over separately selected versioned paths. Use explicit conversion steps, caller-owned native buffers and validated copies at ownership boundaries. | Support bounded multiple named values at the outset. More flexible, with additional shape, lifetime and cumulative budget rules. |

A test size is not a public limit. For example, 8192 bytes would require
10924 characters in padded Base64 before surrounding JSON. That exceeds
the existing output buffer. A new envelope needs separate encoded,
decoded and cumulative limits. Test cap minus one, cap and cap plus one,
including encoded expansion and the combined worst case. Never truncate
or enlarge the existing scalar profile implicitly.

Task 100 still requires exact data and ownership contracts. Tasks 101–104
retain their decisions on conversions, version negotiation, concrete
dependencies, module and process policy, and host transport. No option
waives the integrated qualification and publication gates.
