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

**[A approved](https://github.com/GProcess/universal-engine/pull/180#issuecomment-8305004964) on 2027-01-02.** A [disposable Git 2.56.1 experiment](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304342225)
kept HEAD and the index digest unchanged. A controlled writer changed
and restored a tracked file. Status was clean at both endpoints while
an intermediate raw diff was nonempty. Checking the endpoints cannot
establish one coherent snapshot.

- **A (approved).** Return separate observations. Require independently
  established host stability throughout the read window before combining
  them into a coherent state. This permits individual queries while an
  editor is open without promising an atomic cross-command result.
- **B.** Require that stability even for isolated queries. This simplifies
  the consistency model but excludes otherwise useful individual reads.

Both choices retain the existing namespace, trust, authority and
read-only requirements. Neither permits taking an implicit repository
lock or copying the repository. M12-E06 remains open.

## Independent observations and continuous stability

[GitObservation](../../products/development/src/GitObservation.hpp)
owns each collected native result. A single query needs no cross-command
reservation. GitReadWindow requires a trusted host to reserve stability
before reading and attest the entire interval on release. The reader
is bound to one admitted repository and workspace. Its callbacks are
synchronous, externally serialized, non-reentrant and non-throwing.
A refused reservation starts no reads. On the first incomplete result
the window stops and releases the reservation. Loss of stability preserves
individual results without declaring coherence. Matching endpoints or
a caller-provided revision do not constitute a reservation.

The [private record scanner](../../products/development/src/GitRecords.hpp)
accepts a verified lowercase 40- or 64-digit revision with LF, ordinary
porcelain-v2 and untracked status records, and full-width raw staged and
unstaged changes. Use NUL framing, no rename detection and no submodules.
Reject unsupported forms such as unmerged entries. Check the entire
capture before visiting any change. Paths are borrowed opaque bytes.
Keep the observation alive and unmoved during visits. This check validates
structure, not repository provenance or authorization to use paths.

The [paired measurement](../../products/tests/AdapterMeasurements.cpp)
compares a single scan against direct matching of generated untracked
records. It excludes process execution and capture. The actual admitted
Git reader, host stability policy, independent unchanged-state and
denial controls, installed demonstration and M12-E06 remain open.
