# Task 124 — Source control and diagnostics

[M12 plan](m12-task-plan.md) · [Task 122 closure](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304839203) · [Tool contract](../../docs/tool-integration.md)

The maintainer [approved](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303532029)
the following [A options](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303518234)
on 2027-01-02. Keep this adapter in optional Development. The
[direct-tool observations](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303556680)
guide fixture design. They do not qualify the adapter.

## Approved scope

- **GD-124-01 A.** Use an explicitly admitted Git executable and fixed
  read-only profiles for commit identity, porcelain-v2 status and staged
  and unstaged raw diffs. Use NUL-delimited records. Keep any bounded
  textual patch separate and inert. Disable optional locks, prompting,
  fsmonitor, external diff, text conversion and implicit network or lazy
  fetch. Validate configuration, helpers, attributes and object storage
  before invocation. Reject unqualified repositories or features.
  No traversal into submodules, commit, reset, fetch, push or other
  mutation. Flags alone cannot establish confinement.
- **GD-124-02 A.** Normalize only complete, bounded observations.
  Preserve non-UTF-8 pathname bytes or explicitly refuse unsupported
  representation. Keep launch, exit, stop and capture uncertainty
  separate from diagnostics. Do not publish raw sensitive output or
  implicitly replay an uncertain operation.
- **GD-124-03 A.** Use owned Windows and Linux repositories with known
  commits, staged, unstaged, untracked and deleted entries, and unusual
  names. Cover malformed and truncated data. Independently verify that
  inspection leaves repository metadata and working files unchanged.
  Check denial of unapproved configuration, helpers and network effects.
  Reuse Task 122 supervision. Additional privileged preparation needs
  separate review.

## GD-124-04 — Consistency across commands

**Pending.** A [disposable Git 2.56.1 experiment](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304342225)
kept HEAD and the index digest unchanged. A controlled writer changed
and restored a tracked file. Status was clean at both endpoints while
an intermediate raw diff was nonempty. Checking the endpoints cannot
establish one coherent snapshot.

- **A (recommended).** Return separate observations. Require independently
  established host stability throughout the read window before combining
  them into a coherent state. This permits individual queries while an
  editor is open without promising an atomic cross-command result.
- **B.** Require that stability even for isolated queries. This simplifies
  the consistency model but excludes otherwise useful individual reads.

Both choices retain the existing namespace, trust, authority and
read-only requirements. Neither permits taking an implicit repository
lock or copying the repository. M12-E06 remains open.
