# Exact-tree integration qualification

Approved by the maintainer on 2026-12-23 following the full qualification
of [PR 66](https://github.com/GProcess/universal-engine/pull/66#issuecomment-8009073234).
The preceding full policy repeated 27 jobs and eleven archive checks
after a protected integration with an identical Git tree. The goal is
to avoid redundant native execution, not lower the technical bar.

## Transfer boundary

Retain the original qualification of an identical integrated tree when
the full PR source, configuration and artifact provenance can be
established under the approved input policy. The integrated revision is
different: the original archives and build metadata retain the actual
tested revision. No cross-build binary equivalence, new runtime or
distribution execution, or fresh runner identity is claimed.

```mermaid
flowchart TD
    P["Full PR qualification and independent archive audit"] --> M["Protected integration"]
    M --> T{"Exact tested tree, successful attempts, trusted inputs?"}
    T -->|Yes| E["Retain source evidence; verify original artifact provenance"]
    T -->|No or uncertain| F["Full main qualification and archive audit"]
    E --> C["Durable closure"]
    F --> C
    C --> R["Separate exact-revision release qualification when applicable"]
```

All existing named checks and protected integration remain. The
read-only impact classifier identifies one exact merged PR and its
original head, all four latest full workflow attempts, all native jobs
and successful applicable steps before merge, the actual test merge
recorded in each impact log, exact tested parents and tree, and the five
original provider artifact identities/digests. Original archive bytes
must already have passed the independent verifier before merge. The
proof is recorded in each impact log and the independent PR closure
receipt. Do not rely on an arbitrary PR comment or a user-supplied
workflow status as executable authorization.

The initial source/change policy deliberately refuses CI and dependency
changes, unknown inputs, release version transitions, changes to
Distribution.cmake and changed history/environment-sensitive source
lines, nonregular paths, deletions and multiple integration commits.
This narrow guard and trusted code review are not a general proof of
arbitrary program input independence. Any discovered additional
revision-sensitive dependency requires full qualification and policy
review. Manual runs remain full. Missing, expired, truncated or
inconsistent evidence cannot waive the full matrix. No elevated
permissions, new secrets, persistent caches or protection edits:
only read-only pull-request metadata access is added.

The roadmap is a strategic existing Complete document. Prose-only
modification may retain native and existing distribution evidence
under the existing strict Markdown/fence/link/mode rules. New or
removed shipped documents, changed examples or technical contract
documents still qualify fully before integration.

## INT-01 — conditional protected merge method

Approved by the maintainer following the first successful live product
integration in [PR 68](https://github.com/GProcess/universal-engine/pull/68#issuecomment-8012975456).
Prefer protected rebase for a single-commit PR. For multiple corrective
commits, use protected squash when it preserves the exact qualified
final tree and single-parent eligibility; keep all original PR commits
and evidence. Reverify expected head and base, tested tree and green
checks before integration, then exact main tree and parent afterwards.
No force-push, changes to protection settings or evidence bypass.
Fall back to full qualification whenever equivalence cannot be proved.
PR 68 actually executed four post-integration impact jobs instead of
the former 27-job matrix, avoiding 23 full-matrix jobs and duplicate
archive construction. This is measured job count, not a time guarantee.

## Qualification plan

- Run the existing impact and workflow-tool tests plus new exact-tree
  provider and Git-input positive/negative controls.
- Qualify this CI-policy change with the complete existing pre/post
  matrix and independent five-outer/eleven-inner distribution audits.
  It cannot benefit from its own policy waiver.
- On the first eligible product task, verify real provider evidence,
  four successful post-integration impact receipts, actual skipped
  job inventories and the original independently audited artifacts.
  If the environment refuses proof transfer, preserve the full fallback.
- Compare actual job and elapsed-workflow observations, without
  claiming a measured saving before an eligible integration.
- Keep all official release gates unchanged. A version transition
  forces fresh exact-main full qualification and audited release
  artifacts; no automatic release or tag is authorized.
