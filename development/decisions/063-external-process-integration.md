# Round 59 — External Process Integration

Task 063. Maintainer approval: XPI-59-01 through XPI-59-12, 2026-12-22.

| ID | Approved decision |
| --- | --- |
| XPI-59-01 | Optional host-scoped session owner of the process and channel; no mandatory global registry. |
| XPI-59-02 | Independent versioned interaction protocol over Task 062 portable framing; refuse incompatible versions. |
| XPI-59-03 | Initial negotiation and bounded discovery of contributions of the exact admitted process; no untrusted discovery execution. |
| XPI-59-04 | Validate and copy descriptions into host-owned M03 descriptors; origin determined by the host. |
| XPI-59-05 | Publish the complete coherent catalog or none on refusal or failure. |
| XPI-59-06 | Reuse M03 compatibility, resolution and binding; no duplicated logic. |
| XPI-59-07 | Representative portable uint64 input/output profile, with explicit future representation extensions. |
| XPI-59-08 | Non-reused request identities per session, one active invocation per session initially, strict message sequencing. |
| XPI-59-09 | Host retains authority; qualify effect-free invocation and a representative protected effect mediated by M03; no implicit grant transfer. |
| XPI-59-10 | Distinguish refusal before dispatch, success, confirmed failure and indeterminate outcome; no automatic retry of uncertain effects. |
| XPI-59-11 | Explicit lifetime, interruption, closing and cleanup; disconnection proves neither process termination nor absence of effects. |
| XPI-59-12 | Independent producer, negotiation, actual invocation, refusals, interruption, allocation/performance evidence and complete pre/post qualification. |

Task 064 establishes isolation contracts and admission. No untrusted
execution, remote interaction or release publication is authorized by this round.
