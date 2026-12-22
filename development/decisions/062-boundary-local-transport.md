# Round 58 — Boundary Representation and Local Transport

Task 062. Maintainer approval: BND-58-01 through BND-58-12.

| ID | Approved decision |
| --- | --- |
| BND-58-01 | Optional independent portable representation, framing and local transport mechanisms; no mandatory communication infrastructure. |
| BND-58-02 | Reuse M03 semantic and representation identities and independent versions; no native pointer or RTTI transfer. |
| BND-58-03 | Initial bytes, validated UTF-8 and unsigned 64-bit representation, with explicitly validated custom representations. |
| BND-58-04 | Minimal binary framing, fixed 12-byte header, big-endian explicit widths, independently versioned profile 1.0; reject unsupported versions. |
| BND-58-05 | Default body limit 1 MiB, configurable up to 16 MiB, identity limit 255 bytes, validate lengths before allocation, one assembled frame per direction; no automatic resynchronization. |
| BND-58-06 | Explicit borrowed and owned storage, caller buffers and reuse; no implicit business execution. |
| BND-58-07 | Windows duplex overlapped local named pipes and Linux nonblocking AF_UNIX stream socketpair; controlled peer establishment. |
| BND-58-08 | Explicitly authorized transfer of exactly one endpoint to a trusted child; preserve existing standard streams and controlled inheritance. |
| BND-58-09 | Partial transfer, duplex, bounded backpressure, monotonic deadlines, cooperative cancellation, serialized per-direction operations and safe native operation lifetime; no mandatory worker. |
| BND-58-10 | Distinguish complete frame, EOF, truncation, expiry, partial transfer and native failure; no silent abandonment of partial framing or automatic retry of uncertain effects. |
| BND-58-11 | Trusted local processes only; bounded validation is not confinement, authentication, encryption or business authority. |
| BND-58-12 | Representative positive, negative, generated/fuzz, cross-process, lifetime, inheritance, concurrency, installed SDK, paired timing/allocation and full applicable pre/post qualification. |

Task 063 establishes external contribution negotiation and invocation.
The approved scope does not authorize untrusted execution.
