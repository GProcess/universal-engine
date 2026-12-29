# Task 103 — Optional WebAssembly execution

The maintainer approved [WA-103-01 through WA-103-05](https://github.com/GProcess/universal-engine/pull/143#issuecomment-8182461510)
(all A) on 2026-12-29. [Task 102 closed](https://github.com/GProcess/universal-engine/pull/143#issuecomment-8182616405)
at `379b4b9e4836ee60335242284202e8d48a3642fb`. The [proposal](https://github.com/GProcess/universal-engine/pull/143#issuecomment-8181929011)
and [preflight](099-interoperability-preflight.md) define the trial. Preserve 1.1.0.
No public ABI, installed component, default Rust dependency or plan change.

## Trust and lifetime

```mermaid
flowchart TD
    A["Verified deployment and live policy"] --> B["Admit worker and exact embedded guest"]
    B --> C["Authorized private endpoint"]
    C --> D["Check guest identity and validate module"]
    D --> E["Publish one bounded route"]
    E --> F["Check live authority and input"]
    F --> G["Fresh store, memory and fuel"]
    G --> H["Guest groups checked records"]
    H --> I["Validate response before publication"]
    I --> F
    I --> J["Close channel and collect child"]
```

[WasmExchange](../../src/interop/WasmExchange.hpp) binds an immutable pair of
SHA-256 identities, worker path, working directory and exact host definition
to one session. The trusted owner must verify the protected deployment,
including dependencies and the correspondence of guest and executable, and
keep it immutable through cleanup. A digest string is insufficient evidence.
The fixture uses the private build stage, checks the worker bytes separately
and passes its build-time module digest. The dedicated child compares this
identity before accepting the channel. The worker embeds only the separately
compiled bytes. It never accepts a module path or code over IPC.

Keep the selected definition, its strings and policy context stable and alive.
Borrow disjoint buffers for one call. Serialize lifetime changes and observation
as for [Task 102](102-bounded-exchange.md). Recheck the grant at negotiation,
publication and each invocation as well as the separate launch and endpoint
permissions. No imports, WASI, start, fallback, retry or effect grant.
Only approved code is supported. Process separation and Wasm validation
do not establish OS confinement.

## Private guest ABI v1

| Export | Contract |
| --- | --- |
| memory | One fixed 128 KiB wasm32 memory |
| ue_input, ue_output | Two immutable i32 offsets of disjoint 8742-byte windows |
| ue_invoke_v1 | One i32 input byte count, signed i32 result. 1–8742 means output length. −1 rejects the batch. Other values fail execution. |

The [worker](../../src/interop/wasm/worker.rs) validates and translates once
per session. It checks signatures and window arithmetic before advertising
the route and again in a fresh store and instance per call. Copy only a
complete UEBF input. Read no output on failure. Host validation precedes
publication. Resource exhaustion and traps use distinct remote failures.
Retain the Task 102 deadline, cancellation, dispatch certainty, channel
withdrawal and explicit cleanup rules. The guest has no callback into the host.

The [guest](../../tests/interop/group.rs) maps sample.addends to sample.grouped
via sample.group, kind sample.wasm, contract sample.grouping. All versions
are 1.0.0. Use [keyed_u64](100-bounded-data-contracts.md) on both sides.
Sum in first-seen order using exact key bytes and checked unsigned addition.
A sorted index of at most 128 two-byte offsets avoids repeated linear scans
without reordering the result. Empty stays empty. Overflow rejects the whole
batch. A domain requires an [explicit projection](101-explicit-adapters.md).

The [module profile](../../src/interop/wasm/runtime.rs) limits input to
256 KiB, 256 functions and types, 16 parameters and one result per type,
256 locals per function, 65536 code operators, 16 globals, 16 element and
32 data segments. One optional fixed internal table has at most 16 entries.
Refuse growth, indirect calls, floating point, unknown sections and unsupported
features. Attach store limits before instantiation. Limit recursion to 32,
the interpreter value stack to 64 KiB and each call to 10000000 fuel units.
These limits exclude native allocations, translation time, launch and cleanup.
The host deadline covers the exchange. Cleanup can block.

## Optional dependency review

The [manifest](../../src/interop/wasm/Cargo.toml) disables defaults and selects
stable, std, validate, portable-dispatch and extra-checks. The [lock](../../src/interop/wasm/Cargo.lock)
pins all 21 registry inputs and their SHA-256 values. Eight enter both x64
build graphs. No WAT compiler, JIT, WASI or automatic installation.

| Active inputs | Terms and build review |
| --- | --- |
| [Wasmi, core, ir and collections 2.0.6](https://github.com/wasmi-labs/wasmi/tree/73043945031ca07ab283bcad9d0d45c0c01cb4c7) | MIT or Apache-2.0. Target and optimization configuration, IR generated into Cargo output. Retain the upstream license files. |
| [wasmparser 0.228.0](https://github.com/bytecodealliance/wasm-tools/tree/e66235859a6ec0502bf6f9dcc358953eda4cafcc) | MIT, Apache-2.0 or Apache-2.0 with LLVM exception. Probes compiler version. Retain upstream licenses. |
| bitflags 2.13.3, spin 0.9.9, libm 0.2.16 | MIT or Apache-2.0 for bitflags, MIT for spin and libm. Preserve package notices including libm source notices. Only libm configures target features at build time. |

On 2026-12-29 the locked archives matched all checksums. Reviewed declared
licenses and build scripts, the [RustSec snapshot](https://github.com/RustSec/advisory-db/tree/d64a489f4df0b8af2047fdf7bb6c59b92faa5178)
and OSV for the locked versions. No applicable record found in those checks.
Reassess upstream updates, parser compatibility, active features, build scripts
and notices before updates or distribution. Inactive locked packages include
Zlib and Unicode-3.0 terms. Preserve toolchain notices including Cargo
LICENSE-THIRD-PARTY. No redistribution or general security guarantee follows.

## Qualification

Run `cmake -DUE_BUILD_DIR=<release-build> -DUE_QUALIFY_WASM=ON -P cmake/QualifyBoundedExchange.cmake`
from a configured x64 development shell. The [explicit extension](../../cmake/QualifyWasm.cmake)
uses the pinned Rust 1.101.0 components from the [2026-12-24 manifest](https://static.rust-lang.org/dist/2026-12-24/channel-rust-stable.toml)
and a fresh private Cargo home. Fetch with the lock, then build and test
offline with frozen inputs. The guest is an independent no_std cdylib.
Ordinary builds, CTest and installed packages require none of these tools.

Run on GCC Linux and MSVC Windows Release. Verify import and start refusal
on valid binaries, malformed profiles, offsets, memory, fresh state, recursion,
traps, fuel, maximum records, invalid frames and overflow. Exercise real
child admission, stale pairing, revocation, cancellation before dispatch,
short output and cleanup. No fallback target exists. Compare 128 records
with 64 repeated keys against direct checked C++ grouping and independent
expected frames. Alternate 15 paired samples of 32 calls after warm-up.
Disable IPO and separate timing from host C++ allocation tracking, with
positive setup controls. Worker allocations and total RSS remain outside
this counter. Tasks 104–108 retain integrated host, application, resource,
installation and milestone checks.
