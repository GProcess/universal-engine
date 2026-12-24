# Extension-provided interaction

Task 078 introduces an optional trusted-native framed exchange. A
selected typed codec contribution controls the payload encoding, while
the host owns two independent directional byte-stream lifetimes and
verifies the observed exchange. Existing streams, messages and events
remain independently usable.

```mermaid
flowchart TD
    A["Exact codec point / participant bindings"] --> B["Independent host admission"]
    B --> C["Initiator produces typed request"]
    C --> D["Codec encodes request"]
    D --> E["Bounded FIFO / prefix progress / EOF"]
    E --> F["Verify correlation and decode"]
    F --> G["Responder independently invoked"]
    G --> H["Codec encodes reply"]
    H --> I["Second FIFO / prefix progress / EOF"]
    I --> J["Verify correlation and decode"]
    J --> K["Owned complete reply to initiating caller"]
```

The versioned ue.interaction.framed contract has one required frame
input (SFrameRequest, semantic ue.interaction.codec_request and native
representation ue.interaction.codec_request.native) and one required
bytes output (InteractionBytes, semantic ue.interaction.codec_result
and native representation ue.interaction.codec_result.native).
Participants use input/output payload values with semantic
ue.interaction.payload and representation ue.interaction.payload.native.
All these identities use version 1.0.0. Payloads are owned byte vectors;
only the codec request borrows a span during a synchronous invocation.
No native pointer is encoded in the transmitted frame.

The illustrative framing is version byte 1, direction byte 1 or 2,
eight little-endian correlation bytes, four little-endian payload length
bytes and exactly that many coded payload bytes. The local profile
requires length-preserving lossless encoding. The example codec uses
a reversible byte transform, not encryption or authentication. The
host independently verifies received frame structure, direction,
correlation, length and the decoded payload against the original.
This is not a universal wire protocol or an untrusted transport.

The host selects exact distinct codec, initiator and responder
contributions and the correlation identity of a single exchange.
It checks live point membership, current independent host authorization,
pure complete declarations and exact native representations. The
initial profile rejects protected/nonempty scope, untrusted or hard
isolation requests. Existing invocation admission, mandatory property,
argument, output and condition checks remain independent. Current point/provider and
participant admission are renewed before each directional transfer; final
reply content validation repeats the responder output validation policy. Trusted
native callbacks are not sandboxed. The host must preserve stable
definitions, applicable leases and external synchronization throughout
the exchange and result destruction.

The payload ceiling is 64 KiB, configurable downward; buffer capacity
is positive and at most 64 KiB plus 14 bytes. Each call performs at
most one round trip. A synchronous finite pump fills each host-owned
ByteStream, observes actual backpressure, drains accepted prefixes,
closes writes and observes permanent EOF. No waiting worker, detached
work, automatic routing, overwrite or retry on failure. Correlation is scoped to
this exchange; callers choose unique identities when needed. No persistent
replay protection or cross-session identity tracking is provided. The
two direction streams are created and destroyed independently.
Accepted and received bytes are separate, and complete request
receipt is not responder business success.

A single explicit stop token and optional absolute monotonic deadline
are checked before each prefix operation, invocation and final result.
Optional trusted host progress observation may request cancellation.
On failure streams close; already admitted prefixes are not rolled
back. No forced native interruption or wall-clock guarantee for
arbitrary trusted callbacks. Structured failure retains exact phase,
observed prefixes/closure/EOF, known or conservative behavior facts,
original invocation failure and exception where available. Only a
validated complete owned reply is published.

The independent SDK fixture has a separately compiled codec and
participant implementation, distinct initiator and responder identities,
a request/reply round trip with capacity-one transfers, malformed
frames, partial cancellation, reentry, stale membership and refusal
controls. Paired benchmarks compare the fixed explicitly checked
codec/participant path and selected point path with equivalent
payload, FIFO work and invocation, excluding registration/setup.
Separate timing and allocation executables.

See [Custom Extension Points](custom-extension-points.md),
[Streams](streams.md), [Flow Control](flow-control.md),
[Messages](messages.md) and
[Cancellation and Temporal Semantics](cancellation-temporal-semantics.md).
