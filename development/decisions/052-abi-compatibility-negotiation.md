# Round 48 — ABI Compatibility and Negotiation

Approved by the maintainer on 2026-12-21. Task 052, M05.

| ID | Approved decision |
| --- | --- |
| ABI-48-01 | Optional C++ compatibility and negotiation adapter; preserve Task 051 C boundary. |
| ABI-48-02 | Explicit major/minor identity independent of product version. |
| ABI-48-03 | Only explicitly implemented version contracts; initially ABI 1.0. |
| ABI-48-04 | Caller-ordered finite deterministic preferences, no implicit global selection. |
| ABI-48-05 | Fallback only on explicit compatibility refusal; never hide internal or malformed responses. |
| ABI-48-06 | Validate declared size, established capacity and compatible prefix; exact 12 bytes for ABI 1.0. |
| ABI-48-07 | Returned version must match requested contract; no unknown fields or tables accessed. |
| ABI-48-08 | Structured C++ result preserves failure phase and raw ABI status when available. |
| ABI-48-09 | Controlled local output, check observable modification on failure; never publish invalid result. |
| ABI-48-10 | Borrow live entry point for synchronous query only, retain no module pointer. |
| ABI-48-11 | Previously approved native producers only; no loader, global registry, authority transfer, supposed confinement or mandatory allocation. |
| ABI-48-12 | Version, size, capacity, status, malformed response and selection tests, installed SDK, paired benchmarks and full qualification. |

Only one known contract exists, so explicit refusal exhausts current
known preferences; duplicate entries cannot cause retries. Future
contracts need their own approved layouts. No trust/discovery mechanism
is introduced here. See [the implementation contract](../../docs/abi-compatibility.md).
