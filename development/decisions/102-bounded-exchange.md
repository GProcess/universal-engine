# Task 102 — Native and external bounded exchange

The maintainer approved [IO-102-01 through IO-102-04](https://github.com/GProcess/universal-engine/pull/142#issuecomment-8167600459)
(all A) on 2026-12-29 after [Task 101](https://github.com/GProcess/universal-engine/pull/142#issuecomment-8167274047).
The baseline is `1a36bae3699a50313faf33ad13f6f67824675b42`. The [proposal](https://github.com/GProcess/universal-engine/pull/142#issuecomment-8167290760)
preserves [bounded values](100-bounded-data-contracts.md) and [explicit adapters](101-explicit-adapters.md).
These are private trial contracts. No change to 1.1.0, installed headers, scalar
admission, packaging, automatic discovery, host plans or effect authorization.

## Selection and lifetime

```mermaid
flowchart TD
    A["Trusted owner and live admission"] --> B["Exact bounded catalog"]
    B --> C["Select host definition and validate frame"]
    C --> D["Active C instance with lease"]
    C --> E["Direct child with private channel"]
    D --> F["Check terminal status and output"]
    E --> F
    F --> G["Publish complete value"]
    F --> H["Refuse without partial output"]
```

The embedding code admits only trusted code and owns immutable definitions,
including strings, at stable addresses until close or destruction. Match each
offered contribution ID and version exactly once, including its kind and
contract ID and version. Reject malformed, unknown, ambiguous or duplicate
entries before publication. Each host association supplies one input and
one output with exact semantic and representation versions. No negotiation
of implicit conversions. A catalog ordinal has meaning only within that
session. An invocation selects the exact host object, validates the complete
input and rechecks current authority. No operation accepts an effect request.

Each call borrows disjoint live input and writable output buffers. Keep
the buffers separate from owner, definitions, policy state and native instance.
Retain no borrowed pointer across a call. Both paths check complete output
before publication and preserve unused capacity. No partial result on failure.
Externally synchronize observations and destruction with operations. The
session refuses concurrent and reentrant calls. Do not mutate it from policy
callbacks.

## Native path

[BoundedContribution.h](../../src/interop/BoundedContribution.h) declares
three separate C exports for query, description and invocation. The host
supplies exact function addresses and a shared lease whose stored pointer is
the active instance and whose owner pins both instance and code. Resolution,
trust and activation must precede entry. The fixture uses an independently
compiled and linked C11 translation unit with static code lifetime. It does
not extend dynamic loading or the existing scalar publication catalog.

ABI 1.0 accepts the 16-byte query and 416-byte description layouts with
profile 3, 1–64 entries and zero-padded canonical IDs. Use one immutable
UEBF input and separate caller-owned staging output with 32-bit byte counts.
The conservative limit is 12 + 28 + 2 × 255 + 8192 = 8742 bytes, including
the frame. The producer receives at most the available caller capacity.
It must respect that bound, leave failure outputs unchanged and return the
exact written length on success. A zero or excessive success count, invalid
frame or unexpected association prevents publication. Invocation reports
whether producer code was called and preserves its status. No sizing retry.
No cross-module allocation transfer, asynchronous callbacks or exceptions.
Native code can violate its contract. Staging is not a sandbox.

## External path

Only the existing trusted direct-child platform profiles apply. Preparation,
launch and the exact endpoint transfer require their existing separate
policies. Check live session authority before Hello, at catalog publication
and on every invocation. Use the same monotonic deadline and cancellation
token throughout each operation. Explicit cleanup uses preauthorized
abandonment and can block. Close the channel before collecting the child.
A broken channel alone never proves child exit.

Outer UEBF 1.0, semantic ID `ue.process.bounded_interaction` version 1.0.0,
representation `ue.boundary.bytes` version 1.0.0, body at most 32768 bytes
including metadata. Big-endian integers. First byte is the kind, followed by
an eight-byte request ID. Bootstrap uses ID zero. Calls start at one with
one outstanding request. Never reuse IDs or retry on uncertainty.

| Kind | Direction | Remaining bytes |
| --- | --- | --- |
| 1 Hello | Host to child | Empty |
| 2 Catalog | Child to host | Two-byte count then 1–64 fixed 409-byte descriptions in the [existing field layout](../../docs/external-session.md), bounded profile 3 only |
| 3 Invoke | Host to child | Two-byte ordinal then exactly one bounded frame |
| 6 Result | Child to host | Exactly one bounded frame |
| 7 Failure | Child to host | Eight-byte code, 1 invalid input, 2 resource exhaustion or 3 execution failure |

The independent Hello vector in [ExchangeTests.cpp](../../tests/interop/ExchangeTests.cpp)
has the hex prefix `55454246 0001 0000 00000054 001e 0011`, two big-endian
version triples (1,0,0), the concatenated IDs and `01 0000000000000000`.
A result for the empty bytes fixture nests a 69-byte UEBF frame with
`sample.bytes` and `ue.boundary.bytes`. The two scalar and bounded decoders
refuse each other's traffic. No resynchronization or replay.

Preserve NotDispatched on admission refusal or known zero send progress.
Partial or unknown send, peer loss, bad correlation, invalid terminal
structure and interruption after dispatch leave the result Indeterminate
and withdraw the channel. A valid correlated Failure is ConfirmedFailure.
A structurally valid correlated Result is ConfirmedSuccess even if local
publication fails. Wrong value semantics invalidate the channel. Insufficient
caller space leaves the complete reply consumed and the channel usable.

## Qualification

The ordinary `ue.bounded_exchange` test covers protocol vectors and the C
producer without requiring Rust. For the independent executable, invoke
`cmake -DUE_BUILD_DIR=<release-build> -P cmake/QualifyBoundedExchange.cmake`
from a configured x64 development shell. This explicit qualification command
downloads only the pinned rustc and standard library archives into a fresh
build directory. Verify SHA-256 before extraction and source commit and host
before compiling. No global installation, registry, Cargo or third-party
crate. The [pins](../../cmake/QualifyBoundedExchange.cmake) come from the
[2026-12-24 manifest](https://static.rust-lang.org/dist/2026-12-24/channel-rust-stable.toml).
Rust 1.101.0 is a test toolchain only. Its archives include MIT and Apache
2.0 licenses and additional notices in COPYRIGHT. Retain the notices with
the tools. Reassess patches, checksums, target support and redistribution
before updating or shipping anything. No Rust binary enters a distribution.

The [Rust fixture](../../tests/interop/producer.rs) independently encodes
metadata and validates all three payloads. Linux adopts descriptor 3.
Windows adopts the transferred overlapped pipe and drains pending I/O before
releasing borrowed storage. Run the independent exchange on Linux GCC and
Windows MSVC Release. Test denial, first accepted request, fragmentation,
versions, wrong profile, short output, malformed replies, peer loss, cleanup
and injected receive allocation failure. The common invocation tests check
exact values including embedded zeros, maximum frames, repeated keys and
full unsigned values. The native and protocol test participates in the
normal compiler and sanitizer matrix.

Compare direct validated C, the admitted native path and the Rust process
using identical verified 8192-byte echo frames. Warm the receive buffer,
exclude the first sample, alternate order and report 15 paired medians
of 32 calls. Record setup and cleanup separately. Independent Release
executables disable IPO and separate timing from host C++ allocation
tracking. These measurements exclude child allocations, OS memory and
allocator internals. No inference about untrusted execution, production
latency, parsers or installed host integration.
