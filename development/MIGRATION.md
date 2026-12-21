# Repository-native migration and retirement

## Scope and evidence

The maintainer approved the repository-native workflow (historically numbered 4.0) and direct assistant implementation on branches on 2026-12-21. The maintainer subsequently requested immediate retirement of the former continuity and legacy archive repositories. Repository deletion was not available through the connected interface; actual deletion status must be checked separately. This migration introduces public operational documents, the pending Round 42 and README navigation only; no product source, build, CI, packaging, version or protection change.

The product's canonical documentation already records integrated decisions, including Task 044 cancellation and temporal semantics. The prior qualified baseline is 6eb5a7f0351aef6bc45a0fb712cf1af5e7bd2037, tree 0a067611f49db5e7789593c07138f3ff34321b50, [PR 28](https://github.com/GProcess/universal-engine/pull/28). Historical local journal reported successful synchronization, 17 files, +1441/-8, feature branch removed. Prior qualification record: 54 distinct A test/configuration pairs; 18 B tests; 45 benchmark programs and three allocation-failure tests; 132 instrumented tests; 509 integrated CTest executions across 15 configurations; 11 local archives. Historical remote record: 17 premerge and 17 postmerge successful jobs. These are migrated summaries, not newly executed checks.

Public workflow run references:
| Workflow | PR 28 | Main after integration |
| --- | --- | --- |
| CI | [50816174333](https://github.com/GProcess/universal-engine/actions/runs/50816174333) | [50816892391](https://github.com/GProcess/universal-engine/actions/runs/50816892391) |
| Distribution | [50816174252](https://github.com/GProcess/universal-engine/actions/runs/50816174252) | [50816892327](https://github.com/GProcess/universal-engine/actions/runs/50816892327) |
| Sanitizers | [50816174212](https://github.com/GProcess/universal-engine/actions/runs/50816174212) | [50816892517](https://github.com/GProcess/universal-engine/actions/runs/50816892517) |
| Qualification | [50816174229](https://github.com/GProcess/universal-engine/actions/runs/50816174229) | [50816892583](https://github.com/GProcess/universal-engine/actions/runs/50816892583) |

Prior archive details and earlier private history must be audited for retention before deletion, rather than automatically published. Artifact links may expire. Current migration PR qualification and actual audit evidence belong to its own public record.

## Retirement plan

- [ ] Integrate and verify the repository-native workflow; demonstrate recovery without the separate continuity repository.
- [ ] Inventory unique material in both historical repositories: decisions, source history, evidence, releases/tags, issues/PRs, licenses and obligations. Distinguish canonical product facts from superseded design, private transcripts and personal/local details.
- [ ] Retain required public decisions and non-sensitive durable evidence in this repository; keep private material private. Do not reintroduce obsolete legacy source into the active engine.
- [ ] Check for remaining links, dependencies, consumers and GitHub references, including external links not under our control where discoverable.
- [ ] If unique material needs preservation, create a private backup using existing Git/GitHub facilities and verify recoverability before deletion. A Git mirror alone does not preserve all GitHub issues, PRs, release assets or Actions metadata.
- [ ] Obtain explicit final deletion approval for each precisely identified repository after presenting verified retention and impact. Do not delete anything as part of this migration.

The historical repositories remain intact until the above gates are satisfied. Operational independence is distinct from archival completeness and permanent deletion.
