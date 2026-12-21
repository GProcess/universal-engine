# Round 45 — Streams (Task 048)

Status: all twelve material decisions explicitly approved by the
maintainer on 2026-12-21. The Task 048 pull request and post-integration
evidence determine qualification and closure.

| Decision | Approved contract |
| --- | --- |
| STR-45-01 | Optional independent native local streams; no mandatory broker, transport, thread or universal protocol. |
| STR-45-02 | Representative byte stream using std::byte and std::span; other representations remain possible. |
| STR-45-03 | Preallocated circular storage with a positive fixed byte capacity. |
| STR-45-04 | Partial reads and writes return exact transferred counts; no implicit message framing. |
| STR-45-05 | Stream owns storage; caller owns external buffers, no borrow retained after a call. |
| STR-45-06 | Stable noncopyable/nonmovable stream, fallible Create with unique owner, Capacity, TryWrite, TryRead, Close. |
| STR-45-07 | Multiple producers and consumers with a local mutex and byte FIFO; no interleaving within one admitted transfer, possible between calls. |
| STR-45-08 | Permanent idempotent write close, drain remaining bytes, then explicit EOF as successful zero-byte read. |
| STR-45-09 | Invalid zero capacity or empty span: invalid_argument; full: no_buffer_space; open empty: resource_unavailable_try_again; closed write: broken_pipe; native errors preserved. |
| STR-45-10 | No silent loss, ordinary reallocation, implied authority, isolation, persistence or real-time guarantee. Quiescence required for destruction. |
| STR-45-11 | Boundary, partial transfer, wraparound, byte conservation, closure, EOF, deterministic concurrency and allocation failure tests. |
| STR-45-12 | Independent standard reference, throughput/latency/allocation benchmarks, installed SDK, English documentation and active workflow qualification. |

Implementation details: ByteStream uses at most two bulk copies per
transfer with bounded head/tail arithmetic. Unrepresentable capacity
maps to value_too_large; allocation failure to not_enough_memory.
Invalid empty spans take precedence over state errors; closed writes
take precedence over saturation. No new version, mandatory dependency
or post-V1 product. Task 049 owns advanced waiting and flow control.
