# Round 46 — Flow Control and Failure Semantics (Task 049)

Status: FLO-46-01 through FLO-46-12 explicitly approved by the
maintainer on 2026-12-21. Actual Task 049 PR and post-integration
evidence determine qualification and closure.

| Decision | Approved contract |
| --- | --- |
| FLO-46-01 | Optional local flow control, no implicit worker, global scheduler or new mandatory dependency. |
| FLO-46-02 | Waiting variants for messages, events and streams; preserve direct contracts and costs where possible. |
| FLO-46-03 | Reuse WaitForCondition and protected predicates, native notification, no mandatory busy polling. |
| FLO-46-04 | Explicit backpressure, no silent dropping, overwrite or capacity bypass. |
| FLO-46-05 | Existing OptionalDeadline and monotonic clock. |
| FLO-46-06 | Standard stop token; cancellation of wait is not closure or rollback. |
| FLO-46-07 | Observed readiness before cancellation before expiry; preserve terminal interaction errors. |
| FLO-46-08 | Synchronize readiness and admission; avoid lost wakeups; preserve lifetime and no business destructor under lock. |
| FLO-46-09 | Known partial progress and explicit stop reason for composed transfers. |
| FLO-46-10 | Distinguish indeterminacy from established failure, no implicit retry/rollback/compensation, no universal result type. |
| FLO-46-11 | Saturation, resume, notification, concurrency, close, cancellation, expiry, partial progress and resource tests without sleep oracles. |
| FLO-46-12 | Separate direct and optional cost, allocations, performance, SDK, documentation and applicable qualification. |

Implementation uses separate owning waiting variants, shared private
locked native operations, one condition variable per waiting owner,
and notify-all for heterogeneous predicates. Subscription creation
remains immediate; publication and reception may wait. Stream aggregate
operations are explicit and preserve exact local counts, not transactions.
No product version change. Task 050 qualifies the integrated milestone.
