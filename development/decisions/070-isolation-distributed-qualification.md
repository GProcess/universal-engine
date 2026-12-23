# Round 66 — Isolation and Distributed Interaction Qualification

Task 070. Maintainer approval: QUAL-66-01 through QUAL-66-12, 2026-12-23.
[Task 069 qualified and closed](https://github.com/GProcess/universal-engine/pull/64#issuecomment-8004821466).

| ID | Approved decision |
| --- | --- |
| QUAL-66-01 | Integrated qualification of 061–069 only; preserve approved contracts and scope. |
| QUAL-66-02 | Continuous trusted external producer, local IPC, mediated resource effect and remote authenticated request scenarios; explicit admission at every boundary. |
| QUAL-66-03 | Independently exercise Windows LPAC/Job and Linux Landlock/seccomp/limits profiles. |
| QUAL-66-04 | Missing protection, invalid evidence, incompatible contracts and denied authority refuse without weaker fallback or untrusted execution. |
| QUAL-66-05 | Demonstrate positive and negative native resource restrictions and mediated budgets; document exact limits. |
| QUAL-66-06 | Local and remote independent instance cooperation, IPv4/IPv6 loopback, mutual certificate trust and explicit peer identity; no automatic discovery or unsupported cross-host claims. |
| QUAL-66-07 | Executing instance controls all grants and effect-time authorization. |
| QUAL-66-08 | Interruption, malformed messages, same-session replay, uncertainty and failure containment; no automatic retry or rollback claim. |
| QUAL-66-09 | Equivalent phase-specific reference workloads, separated timing and C++ allocations, resource evidence and limitations. |
| QUAL-66-10 | Full existing native/configuration/sanitizer/SDK/distribution matrix and independent archive audits before and after integration; optional dependency remains optional. |
| QUAL-66-11 | Map all nine M06 exit criteria to current evidence, historical PRs and explicit profile limitations. |
| QUAL-66-12 | Prepare qualified development candidate 0.5.0 and local release handoff; official publication remains a separate explicit gate. |

The [qualification map](../../docs/isolation-distributed-qualification.md)
defines the representative scenario, evidence and limits. Task PR records
exact revision-specific receipts. No new public contract or mandatory
dependency is introduced. No tag or official release is authorized.
