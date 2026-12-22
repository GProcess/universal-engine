# Development workflow and CI/CD optimization

Approved by the maintainer on 2026-12-23: OPT-01 through OPT-12.
Task 067 [closure](https://github.com/GProcess/universal-engine/pull/61#issuecomment-7972271346)
at 43176e5a2738ecb6bb418ee441c29e31d8ab97f4. No functional task number or
release change. Round 64 is suspended pending this work.

## Baseline

Qualification push workflow 51196839262. Actual first-to-last job log timestamps,
excluding queue time; shared runners, not controlled hardware.

| Toolchain | Job | Seconds |
| --- | --- | ---: |
| GCC | 158129730109 | 466.351 |
| Clang | 158129730151 | 453.039 |
| MSVC | 158129730115 | 838.386 |

The previous API job-duration fields were absent; these measurements are from
the log timestamps. MSVC benchmark phase followed the optional configurations,
with roughly nine minutes between the final optional check and benchmark completion.
Baseline audit: 11 inner archives in 0.172 seconds, excluding download and manifest
preparation; independent audit still mandatory.

## Scope and evidence ledger

| Decision | Work | Evidence required |
| --- | --- | --- |
| OPT-01 | Batch operations and reuse exact fetched context | Fewer redundant calls; exact ref guards |
| OPT-02 | Shared local and CI formatter preflight | Same pinned formatter; failure control |
| OPT-03 | Targeted development checks | Full final checks unchanged |
| OPT-04 | Secure compiler cache | Toolchain/dependency identity, poisoned-cache negative controls, cold/warm measurements |
| OPT-05 | Resource-bounded parallelism | Actual runner logs, memory and CPU bounds |
| OPT-06 | Deduplicate equivalent builds | Provenance, exact flags, dependency identity; no loss of independent gates |
| OPT-07 | Dependency impact graph | Conservative unknown-input fallback, regression fixtures |
| OPT-08 | Pre/post evidence reuse | Demonstrated applicable equivalence, fresh revision metadata |
| OPT-09 | Optimize tests and benchmark scheduling | Same checks and benchmark methodology |
| OPT-10 | Independent automated archive audit | Positive and corrupt archive controls, trusted manifest |
| OPT-11 | Automated inventories and reports | Exact revisions, Git diffs, actual job and artifact receipts |
| OPT-12 | Continuous workflow measurement | Cold and warm execution, queue and runner consumption separately |

## First candidate

Split existing per-toolchain qualification into optional and benchmark workers.
The original named qualification gates remain fail-closed aggregates. Preserve
all configurations, the native mixed compiler test, library-only packages,
installed SDK verification, 35 allocation programs, timing workloads, sanitizers
and independent normal distribution builds. GCC without-tests remains in CI.
No cache or qualification bypass yet. Benchmark executions are not parallelized
inside one runner. Worker build parallelism is bounded by four processors and
available memory (three GiB reserved for the runner and three GiB per build job).
The environment reports the selected parallelism and phase durations. New workers
may increase billed runner usage or queue delay; measure both critical path and
aggregate job duration before accepting the change.

The shared reference formatter script is usable before publication in a local
worktree with clang-format 19.1.7. Stage new source files first. The default is
check-only; --fix is explicit. No claim of pre-publication execution is made for
connector-only edits without a local worktree.

Remaining: secure caching, exact dependency/provenance reuse, automated manifest
and provider receipts, and real full pre/post comparison. Do not mark the overall
optimization complete before each obligation is qualified.

## Independent audit prototype

The standard-library Python verifier at `.github/scripts/audit_distributions.py`
accepts a trusted manifest and original provider ZIPs, not extracted payloads.
Invoke `python .github/scripts/audit_distributions.py MANIFEST DIRECTORY --output RECEIPT`.
The manifest is external to the archives: schema 1, exact revision and version,
five provider filenames and SHA-256 digests with compiler and library-only flags,
and expected per-platform/profile installed paths mapped to independently
established SHA-256 or Git blob SHA-1 hashes. Null is reserved for generated
files; the manifest must not be derived from the archive under verification.
The script does not yet obtain or qualify the trusted manifest automatically.
Keep the independent verification obligation and manual fallback until the
manifest builder and adversarial regression tests have also been qualified.
