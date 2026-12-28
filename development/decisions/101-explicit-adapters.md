# Task 101 — Explicit bounded adapters

The maintainer approved AD-101-01–03 (all A) on 2026-12-28:
[approval](https://github.com/GProcess/universal-engine/pull/141#issuecomment-8165584678)
and [proposal](https://github.com/GProcess/universal-engine/pull/141#issuecomment-8165236777).
The qualified baseline is `4a9322f6040366084adfe6f09dbdfa1800e6c8cc`. Task 100 and its
[bounded data contracts](100-bounded-data-contracts.md) remain unchanged.
The private C++23 component is not installed or linked into the mandatory
core. Product identity remains 1.1.0.

## Exact selection and guarantees

The embedding component supplies a borrowed immutable catalogue of trusted
definitions. Select the adapter ID and version and exact source and target
semantic/representation associations, including versions. No match or
duplicate exact match is invalid_argument; a matching ID and endpoint shape
with an incompatible version is protocol_not_supported. Unknown operation
or unsatisfied policy is operation_not_supported. Malformed declarations
are invalid_argument. Unrelated definitions are not executed or selected.
All identity storage must remain live and immutable during the call.
No graph search, automatic selection, dynamic code or implicit authority.

| Operation | Exact endpoint constraint | Guarantee on success |
| --- | --- | --- |
| Identity | Same full association, all three representations | Lossless, reversible |
| BytesToUtf8 | Same semantic ID and version, bytes to UTF-8 | Lossless, reversible on accepted UTF-8 |
| Utf8ToBytes | Same semantic ID and version, UTF-8 to bytes | Lossless, reversible |
| GroupingProjection | Different semantic IDs, both keyed_u64 | Lossy, irreversible |

The last operation requires a trusted declaration that the source records
already denote grouping addends under the target contract. It preserves
order, repetitions, exact key bytes and uint64 bits but discards a domain
distinction. Require AllowLossy and refuse RequireReversible. No inverse
is inferred. No arbitrary semantic equivalence, parser or application
identity is introduced. Fixture identities are not deployed contracts.

## Execution and ownership

```mermaid
flowchart LR
    A["Trusted catalogue + caller selection"] --> B["Exact definition and policy"]
    C["Borrowed source frame"] --> D["Validate source"]
    B --> D
    D --> E["Construct target view and validate"]
    E --> F["Check output aliasing and capacity"]
    F --> G["Encode into caller buffer"]
    E --> H["Explicit owned target copy"]
```

All successful operations preserve the exact payload bits. The target frame
is independently validated with the existing bounded codec. Source and
target validation are unconditional, including when the existing conversion
policy does not require them. Invalid UTF-8 refuses before writing; no
normalization or replacement. The borrowed output path has no mandatory
allocation. No output overlap with payload, source metadata, selection or
catalogue storage; no writes on refusal and unused capacity is preserved.
The owned path copies the entire validated target frame and reports
not_enough_memory on allocation failure. Reacquire views from the retained
owner after movement. Conversion policy is not effect authorization.

## Qualification plan

Extend existing bounded-data test and allocation executables and the
paired boundary timing/allocation benchmarks. Cover exact round trips,
empty and maximum payloads, wrong/duplicate/missing selections, invalid
declarations, versions, malformed UTF-8, semantic projection and refusal,
aliasing, output capacity, retained ownership and allocation failure.
Compare a selected bytes-to-text adapter with explicit direct bounded
validation/encoding and identical verified output. Separate timing and
allocation instrumentation; no timing threshold. Retain all existing
full regression and independent archive gates. Hosted development
preflight is diagnostic; no local reference formatter or native checkout
qualification is claimed.

Tasks 102–104 retain their own ABI/session, Wasm and host decisions.
No SDK change, runtime dependency, process execution or release authorized.
