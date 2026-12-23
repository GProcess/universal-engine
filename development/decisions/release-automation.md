# Release automation — AUTO-01–AUTO-06

Approved by the maintainer on 2026-12-23 after official v0.5.0 publication.
This governs future releases only; it is not authorization to publish
another version. The active [workflow](../WORKFLOW.md#61-maintainer-local-official-publication)
defines the executable gates.

| ID | Approved decision |
| --- | --- |
| AUTO-01 | Full qualified remote evidence is primary; do not repeat equivalent local configurations routinely. |
| AUTO-02 | Require only indispensable local evidence when remote guarantees are insufficient, an anomaly requires reproduction, or controlled local measurements/hardware are necessary. |
| AUTO-03 | Prepare notes, full changelog, original artifact inventory, hashes and independent audit autonomously, reusing existing scripts. |
| AUTO-04 | Assess delegated manual GitHub Actions publication; use minimal maintainer CLI fallback until qualified. |
| AUTO-05 | Preserve qualification, provenance, explicit approval, protected integration and exact draft/tag/asset integrity. |
| AUTO-06 | Limit maintainer intervention to material decisions, exact release approval and actions inaccessible to the assistant. Supply necessary commands inline. |

## Baseline and boundary

v0.5.0 was qualified by 54 pre/post remote jobs, 22 independent
archive audits and nine local phases, then published through GitHub CLI.
[Publication receipt](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8008011861).
Remote full matrices already include the native, optional, sanitizer,
benchmark, installed SDK and distribution checks. Local diversity is
valuable when needed but not a second mandatory copy of every gate.
No reduction of the existing remote pre/post coverage or independent
audit is authorized. Controlled timing remains distinct from runner
observations. Local worktree synchronization may be grouped.

## Preparation and delegation

```mermaid
flowchart TD
    Q["Exact qualified main and original artifacts"] --> A["Independent read-only audit"]
    A --> M["Exact manifest and English notes"]
    M --> D{"Indispensable local evidence?"}
    D -->|Yes| L["Smallest sufficient local check"]
    D -->|No| H["Explicit version and revision approval"]
    L --> H
    H --> P["Verified delegated publication or minimal CLI"]
    P --> V["Independent final tag and asset verification"]
```

Reuse the existing provider receipt, build audit manifest and archive
audit scripts under .github/scripts. Keep generated-text references
independent from the distributions under inspection. Capture actual
run attempts, original artifact identities, source revision and exact
asset hashes. No routine local builds or manual asset selection.

## GitHub Actions feasibility

GitHub documents manual workflow dispatch from the Actions tab,
GitHub CLI or REST API, with repository write access and a workflow
present on the default branch. The workflow token can create releases
when the publishing job has contents: write. References:
[manual dispatch](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow)
and [workflow permissions](https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax).
The available connector exposes read/download and PR operations, but
not a release creation/upload or dispatch action. A maintainer can
therefore trigger a future qualified manual workflow, reducing local
publication to one explicit action; direct assistant dispatch is not
currently demonstrated.

Proposed controlled path: a manual dispatch from protected main,
explicit approved version, commit, receipt and manifest identifiers;
read-only preparation/validation, then a narrowly scoped publishing
job using the repository token, with serialized publication and exact
draft verification. Never run privileged publication from a PR, fork,
arbitrary branch, automatic push or untrusted artifact code. Treat all
inputs as data, not shell code. Validate exact main, version, run
attempts, artifact provenance, independent manifest, tag absence and
asset digests before mutation. No additional permanent secret or
protection change. Preserve failed drafts for inspection. Independently
check final release status, tag and each remote digest.

This is a feasibility assessment, not an enabled workflow or a
successful privileged dispatch. Before adopting it, qualify the
implementation with non-publishing negative controls (wrong SHA,
version, branch, missing approval, stale artifact, digest mismatch,
existing tag/draft and concurrency), verify actual repository
permissions without weakening protections, and separately authorize
any material security/settings changes. No real release is created
as a dry run. The existing minimal CLI fallback remains effective
until a delegated path is qualified. A future release always requires
its own explicit authorization.
