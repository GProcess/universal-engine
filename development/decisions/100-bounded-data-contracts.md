# Task 100 — Bounded data contracts

The [Task 099 closure](https://github.com/GProcess/universal-engine/pull/136#issuecomment-8148918972)
and [DT-100-01–05 approval](https://github.com/GProcess/universal-engine/pull/136#issuecomment-8149140122)
authorize this increment on `bcb57df1f70ae4e3f8b30426af979e7831f76ebe`. Preserve the 1.1.0 identity.

## Portable profile

One explicitly selected UEBF 1.0 frame per value. The semantic identity
and version must match the caller-selected association exactly. The
representation identity and version must also match exactly.

| Representation | Version | Payload |
| --- | --- | --- |
| ue.boundary.bytes | 1.0.0 | 0–8192 opaque bytes |
| ue.boundary.utf8 | 1.0.0 | 0–8192 well-formed UTF-8 bytes, including NUL |
| ue.interop.keyed_u64 | 1.0.0 | 0–128 ordered records, each with a 1–32 byte UTF-8 key and an unsigned 64-bit value |

All limits apply together. They are the approved initial trial bounds,
not new limits for existing transports. The record payload begins with
a two-byte count, then one-byte key length, exact key bytes and eight
value bytes per record. Multibyte integers are big-endian. Maximum
batch size is 5250 bytes; empty batch is two zero bytes. Preserve
order, repetitions, all integer bits and exact key bytes. No implicit
normalization, grouping, sorting, conversion, authority or publication.

```mermaid
flowchart LR
    A["Borrow immutable frame"] --> B["Exact selected identities and versions"]
    B --> C["Validate bounded payload"]
    C --> D["Borrow validated view"]
    C --> E["Explicit owned wire copy"]
    C --> F["Encode into separate caller buffer"]
```

The private C++23 component reuses the existing frame and UTF-8
mechanisms. It is not linked into the mandatory core or installed SDK.
Record decoding validates the entire payload before writing any view.
Encoding validates the complete input, capacity and nonoverlap before
writing. Unused output capacity is untouched. Invalid content or identity
returns invalid_argument, incompatible version protocol_not_supported,
exceeded capacity message_size and allocation failure not_enough_memory.
A retained value owns the entire encoded frame including identities;
reinspect the owner after move or mutation. All borrowed storage must
remain alive and immutable throughout inspection and subsequent use.

The private component does not introduce a domain parser or transport.
Task 101 retains explicit adapter decisions; Tasks 102–104 retain
negotiation, process and module policies and host envelope decisions.

## Candidate qualification

The tests use independent byte vectors and exercise record and frame
truncation, bounds, repeated keys, full unsigned values, embedded NUL,
malformed UTF-8, output preservation, identity and version refusal,
aliasing and ownership across source destruction and movement. A separate
allocation-instrumented Release test includes positive controls,
allocation failure and refusal before allocation.
The existing paired boundary executables also compare bounded opaque and
UTF-8 frames with explicit validation using the original frame API, and
128 maximum-length records with an independent fixed-schema reference.
Each path checks equal results and wire bytes, alternates seven samples
and measures separate timing and allocation builds. No transport,
controlled-machine timing or full M10 application result is implied.

Connector-only candidate: no local checkout, native compilation or
reference formatter run is claimed. Full applicable hosted qualification,
paired resource evidence and independent distribution archive audit remain
mandatory before integration. No release or SDK change is authorized.
