# Round 60 — Isolation Contracts and Admission

Task 064. Maintainer approval: ISO-60-01 through ISO-60-12, 2026-12-22.

| ID | Approved decision |
| --- | --- |
| ISO-60-01 | Portable isolation contracts independent of native backends. |
| ISO-60-02 | Explicit distinction between trusted and untrusted subjects. |
| ISO-60-03 | Independently versioned, extensible protection profiles. |
| ISO-60-04 | Restrictive policy by default. |
| ISO-60-05 | Required guarantees distinct from backend capabilities. |
| ISO-60-06 | Verify protections before any untrusted execution. |
| ISO-60-07 | Refuse rather than automatically downgrade protection. |
| ISO-60-08 | Explicit restrictions on resource access. |
| ISO-60-09 | Explicit consumption limit contracts. |
| ISO-60-10 | Renew authority at the final gate and reject changed preparation or environment. |
| ISO-60-11 | Structured evidence and refusal reasons. |
| ISO-60-12 | Qualify contracts using simulated backends; do not execute untrusted code. |

The initial profile deliberately supports denied or host-mediated resource
access, not general native resource grants. Native enforcement, immutable
launch preparation and the final atomic verify-and-launch mechanism are
subject to subsequent backend decisions. Simulation receipts never
authorize native execution. Tasks 061–063 remain trusted-only.
