# Round 53 — Contribution Publication and Invocation

Task 057. Maintainer approval: PUB-53-01 through PUB-53-12, 2026-12-21.

| ID | Approved decision |
| --- | --- |
| PUB-53-01 | Optional host-scoped publication adapter, separate from loading and activation; no mandatory global registry. |
| PUB-53-02 | Publish only exact active instances with satisfied dependencies. |
| PUB-53-03 | Separate versioned C contribution interface; preserve existing loading and activation ABIs. |
| PUB-53-04 | Validate and copy producer descriptions into host-owned representations; no unqualified producer-borrowed data. |
| PUB-53-05 | Stage and validate a complete batch; no partial publication. |
| PUB-53-06 | Reuse M03 identities, compatibility, resolution and binding; distinguish absent, incompatible and ambiguous candidates. |
| PUB-53-07 | Explicit bounded C representations, buffers and sizes; no STL, C++ exceptions or mandatory universal serialization across the ABI. |
| PUB-53-08 | Adapt to existing invocation mechanisms with checked arguments, outputs, contracts and exact producer association. |
| PUB-53-09 | No authority implied by publication; qualify effect-free invocation and a representative M03-mediated effect; refuse unsupported effects. |
| PUB-53-10 | Structured validation, admission and producer failures; no invalid output publication or general rollback claim. |
| PUB-53-11 | Keep native modules and instances reachable for calls; explicit synchronization; complete lifetime and removal are Task 058. |
| PUB-53-12 | Independent C/C++ Windows/Linux fixtures, publication and refusal, duplicates, ambiguity, incompatibility, authority, failures, invalid sizes, allocations, performance and full qualification. |

Candidate implementation and qualification evidence are tracked by the task PR.
