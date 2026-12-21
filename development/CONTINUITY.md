# Development continuity

Workflow: [active Git revision](WORKFLOW.md). Public versions follow [unified versioning](VERSIONING.md). This is a minimal entry point, not a second roadmap or a duplicate Git log.

## Resume

Read AGENTS.md and WORKFLOW.md at the verified main revision, check the [roadmap](../docs/roadmap.md), actual open PRs, refs, and applicable workflow results. Use the latest verified state, not the last written status if they differ. If a candidate is open, resume its unresolved qualification or implementation gate; do not recreate it. If the migration PR is still open, finish its qualification before starting product work.

## Migration baseline

Product main at migration start: 6eb5a7f0351aef6bc45a0fb712cf1af5e7bd2037. [PR 28](https://github.com/GProcess/universal-engine/pull/28) integrated Task 044. Local synchronization was reported successful by the maintainer and reconciled with public main. Development and official product version were 0.2.0; M03 complete, M04 4/10, 44/90 tasks closed. These are historical snapshot values, not dynamic counters. The [roadmap](../docs/roadmap.md), releases and Git history supersede this snapshot.

## Strategic direction

The approved [Universal Ecosystem vision](../docs/universal-vision.md)
consolidates the long-term scope, naming, twelve dimensions and prospective
post-V1 horizons. The pre-V1 conceptual review is recorded in section 8.1
of the vision; it found no demonstrated architectural blocker and is not
a proof of total coverage. Finish the current V1 roadmap first. At V1,
jointly review actual coverage and choose future directions; do not start
additional prospective products merely because the vision is recorded.

## Next material decision

[Round 46 — Flow Control and Failure Semantics](decisions/049-flow-control.md) was approved and qualified. Task 050 completes the M04 qualification scope without new public execution contracts. On main, the integrated roadmap and actual Task 050 PR evidence determine closure. Development version 0.3.0 is not an official release; obtain explicit publication approval after qualification. Then collaborate on the M05 native extension and integration contracts. Preserve earlier approved decisions; local synchronization may be grouped.

No private repository is required to resume new development. Historical migration and retirement considerations: [MIGRATION.md](MIGRATION.md).
