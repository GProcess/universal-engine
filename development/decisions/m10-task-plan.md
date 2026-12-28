# M10 — Integration & Interoperability task plan

On 2026-12-28 the maintainer selected option A and approved
[M10-P01–P06, Tasks 099–108 and M10-E01–E12](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148549902).
The [roadmap](../../docs/roadmap.md#183-m10---integration-and-interoperability) records the complete
sequence, dependencies and evidence mapping. Apply the
[milestone planning gate](../WORKFLOW.md#31-milestone-planning-gate)
and [unified versioning policy](../VERSIONING.md).

## Starting point

[Main after the documentation update](https://github.com/GProcess/universal-engine/pull/134#issuecomment-8148615093)
is `fe1465ae9db5d427a72b6924d4b0fa40dc8d68cd`,
tree `11b3186bfa1c18b45f92d372b8cd19d63eb43892`.
The [M09 qualification](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148292361)
and [publication receipt](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148469937)
identify the reference build at `4089695375d695c07913550420748caef8cc89a4`.
Retain its evidence within its original scope.

[Semantic types](../../docs/representation-extension.md),
[explicit conversions](../../docs/conversion-compatibility.md) and
[bounded frames](../../docs/boundary-representation.md) already separate
meaning from representation. Frames support bytes, UTF-8 and uint64.
[Requests](../../app/host/Request.hpp), [plan inputs](../../app/host/CompositionRequest.hpp),
[native calls](../../include/ue/abi/Contribution.h) and
[external sessions](../../docs/external-session.md) still use scalar
invocation profiles. A valid frame establishes neither semantic agreement
nor permission. Reuse existing authority, dispatch and composition.

## Decisions

| ID | Approved scope |
| --- | --- |
| M10-P01 | Adopt M10 next. Run a saved heterogeneous workflow from installed distributions without a bespoke C++ host. |
| M10-P02 | Add bounded UTF-8, opaque bytes and one bounded collection of versioned records. Require explicit validated mappings. Preserve legacy scalar paths. No general object graph or automatic converter search. |
| M10-P03 | Qualify native and external routes, an independent producer in a language other than C/C++, and an optional WebAssembly route. Keep language tooling and runtime out of the mandatory core. No automatic installation or implicit access. |
| M10-P04 | Deliver two local, deterministic applications. Aggregate integer measurements from tabular input and summarize structured logs by severity. Reuse at least one contribution. Keep effects separately authorized. |
| M10-P05 | Adopt Tasks 099–108 and E01–E12 in the roadmap. Require integrated, independent qualification. |
| M10-P06 | Aim for 1.2.0 only if compatible. Keep 1.1.0 until a separate transition decision. Preserve the separate publication gate. |

## Tradeoffs and limits

A text-and-bytes-only milestone would leave record interoperability
unproven. Deferring WebAssembly would leave the third execution route
untested. General recursive data or automatic conversion search would
add resource and ambiguity risks beyond the two applications.
If a candidate cannot meet portability or trust requirements, bring
the scope decision back to the maintainer.

Exact schemas, sizes, conversions, ABI and protocol extensions, language,
runtime, hosting model, permissions and resource limits remain separate
decisions. Do not infer sandboxing from the module format or automatic
compatibility from a shared version. No new product, permanent daemon,
distributed deployment or mandatory core dependency is included.

Task 099 follows integration of this planning change. Its preflight must
distinguish previously measured behavior from estimates and unknowns.
Implementation depends on the applicable detailed approvals. A version
transition and official publication each require a separate decision.
