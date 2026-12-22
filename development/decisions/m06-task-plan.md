# M06 — Isolation and Distributed Interaction task plan

Approved by the maintainer on 2026-12-22, before implementation of Task 061.
Target product version: 0.5.0. Latest official release: v0.4.0.
The [canonical roadmap](../../docs/roadmap.md#93-implementation-tasks)
defines the ten approved task identities (061–070), scope, deliverables,
prerequisites, execution order and all nine exit-criteria evidence mappings.

The approved order is trusted external process foundation, portable
boundary representation and local transport, external process integration,
isolation contracts and admission, Windows and Linux isolation backends,
resource control and failure containment, local multi-instance interaction,
remote distributed interaction, and integrated qualification. Independent
backend test and documentation preparation may proceed in parallel;
implementation remains subject to task-specific decisions and prerequisites.

Preserve the portable minimal core, established M00–M05 contracts, explicit
authority, nonprivileged operation by default, bounded communication and
resource-efficiency goals. Use established platform protections and
cryptographic implementations where required. No native pointer transfer,
automatic weakening of required protection, implicit authority transfer,
mandatory central coordination or automatic retry of indeterminate effects.
Tasks 061–063 cover trusted processes only. Effective protection must be
established before executing untrusted code, or execution must be refused.
The supported Windows and Linux protection profiles must be qualified
independently; process separation alone is insufficient.

The initial scope excludes general distributed orchestration, consensus
and storage, proprietary hypervisors and container systems, automatic
process migration, programmable composition and universal confinement
on all platforms. These are milestone boundaries, not permanent limits
on the engine. Detailed mechanisms, public contracts and security choices
require separate per-task approval. Next decision: Round 57 — External
Process Foundation. Integrated qualification and official publication
remain separate; planning does not advance the product version.

M05 baseline: [v0.4.0](https://github.com/GProcess/universal-engine/releases/tag/v0.4.0)
at e984577a6225b0437054d3b372e18eb7e2752d44, with
[publication evidence](https://github.com/GProcess/universal-engine/pull/52#issuecomment-7946517113).
