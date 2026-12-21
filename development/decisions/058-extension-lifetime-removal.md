# Round 54 — Extension Lifetime and Removal

Task 058. Maintainer approval: LIFE-54-01 through LIFE-54-12, 2026-12-22.

| ID | Approved decision |
| --- | --- |
| LIFE-54-01 | Explicit coordinator-scoped lifetime management; no mandatory global registry. |
| LIFE-54-02 | Explicit activity, quiescence, deactivation, retirement and failure states. |
| LIFE-54-03 | RAII tracked leases for exact instance references; permanent anchoring for untracked legacy borrows. |
| LIFE-54-04 | Protect the entire invocation and synchronous callback duration. |
| LIFE-54-05 | Nonblocking quiescence; close admission and observe outstanding uses; defer/refuse rather than force interruption. |
| LIFE-54-06 | Atomically withdraw operational contributions, reject stale bindings and preserve descriptor lifetime. |
| LIFE-54-07 | Refuse withdrawal of a required dependency; reverse selected dependency order, including selected optional dependencies. |
| LIFE-54-08 | Independently negotiated lifecycle C ABI; retain compatibility with older potentially non-removable extensions. |
| LIFE-54-09 | Producer-owned deactivation and release, at most once after a native attempt; no cross-allocator release. |
| LIFE-54-10 | Release a native loader reference only with established safety conditions; retain resources otherwise. |
| LIFE-54-11 | Current trust, environment and authority; structured errors and conservative failure retention. |
| LIFE-54-12 | Independent C fixtures, reference/lease, dependency, concurrency, reentrancy, failure and removal tests, paired benchmarks and full pre/post qualification. |

Candidate implementation and qualification evidence are tracked by the task PR.
