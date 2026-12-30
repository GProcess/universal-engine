# M11 — Persistent & Distributed Operation task plan

On 2026-12-30 the maintainer [approved Plan A](https://github.com/GProcess/universal-engine/pull/150#issuecomment-8219426777)
from the [complete proposal](https://github.com/GProcess/universal-engine/pull/150#issuecomment-8219136711).
The [roadmap](../../docs/roadmap.md#184-m11---persistent-and-distributed-operation) records
Tasks 109–118, their prerequisites, parallel work and M11-E01–E12.
Apply the [planning gate](../WORKFLOW.md#31-milestone-planning-gate)
and [versioning policy](../VERSIONING.md).

## Baseline and objective

[Task 108 and M10](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8218005496)
closed at `6e09d5d0479aa3510bc6e4f27f6b97a919a93118`.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8219008778)
covers all 22 files of v1.2.0.
[Main after documentation closure](https://github.com/GProcess/universal-engine/pull/150#issuecomment-8219129152)
is `79cb2040a05099b9d933071aa3513dc905b07cf4`,
tree `32ab152e39e7f6a0db56288a198f130c7b1a3cf0`.

The [local profile](https://github.com/GProcess/universal-engine/blob/v1.2.0/docs/local-multi-instance.md) covers trusted same-user peers. The [optional remote profile](https://github.com/GProcess/universal-engine/blob/v1.2.0/docs/remote-distributed-interaction.md) already supports bounded scalar sessions, mutual TLS and exact pinning with local authority at effect time. Its loopback evidence leaves deployment across machines unproven. A long-lived host can own successive finite sessions. It must not extend expired deadlines or inherit authority after restart.

## Approved decisions

| ID | Boundary |
| --- | --- |
| M11-P01 | Adopt M11 next for Windows and Linux. Deliver an optional foreground host, explicit integration with each platform's service manager and local administration. No installation, startup, network exposure or elevation by default. |
| M11-P02 | Opt in to one bounded versioned checkpoint for an example workload. Preserve progress only under explicit recovery rules. Exclude secrets, authority, live sessions, arbitrary process snapshots and automatic replay of effects. No mandatory storage backend. |
| M11-P03 | Demonstrate one existing protected scalar operation between two distinct networked Windows and Linux hosts, in both role assignments. Use explicit peer provisioning, fresh incarnations and finite quotas. No general remote administration, discovery, cluster coordination or new wire format assumed. |
| M11-P04 | Distinguish refusal before dispatch, confirmed completion and indeterminate effects. Show safe operator recovery after interruption. No blind retries, durable deduplication promise, replication or exactly-once claim. |
| M11-P05 | Adopt Tasks 109–118 and M11-E01–E12 in the roadmap. Require actual supervised and cross-host evidence, explicit limits and independent distribution inspection. |
| M11-P06 | Keep 1.2.0 during development. Consider 1.3.0 only for compatible additions after a separate version decision. Preserve a distinct publication gate. |

## Alternatives and limits

A covers both real service operation and recovery across machines with one small workload. It costs two supervised environments and controlled network fault tests. B would retain foreground operation, local control, checkpoints and two-host tests but defer OS supervision, reducing setup cost and leaving the service objective open. C would prioritize supervised local operation and storage, postponing the two-host and partition work to a later milestone. Either narrower alternative needs a revised plan and explicit exit criteria.

No qualified two-host facility or permission to change machines is presumed. If unavailable, identify the gap in 109 and keep the affected exits open. Existing loopback and on-demand proofs remain valid within their original boundaries.

## Execution boundary

Integrate this plan before operational preflight. Task 109 compares
approaches and identifies the next decisions. Public interfaces, ownership
contracts, persistence format, peer provisioning, security policy, service
setup and packaging remain subject to their applicable reviews. The
approved outcome does not select a storage engine, require a new protocol
or introduce a mandatory dependency. Keep the existing on-demand host
and independent library consumers usable.
