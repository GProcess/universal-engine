# Development workflow and CI/CD optimization

Approved by the maintainer on 2026-12-23: OPT-01 through OPT-12.
Task 067 [closure](https://github.com/GProcess/universal-engine/pull/61#issuecomment-7972271346)
at 43176e5a2738ecb6bb418ee441c29e31d8ab97f4. No functional task number or
release change. Round 64 is suspended pending this work.

## 2026-12-30 — Execution-count optimization (OPT-A–OPT-D)

[Maintainer approval #157](https://github.com/GProcess/universal-engine/issues/157).
Task 112 actually used two development preflights and ten full PR
workflow runs across two source candidates, followed by five lightweight
main assessments. The corrected PR completed 58 jobs; exact-tree
integration avoided the 53 non-impact jobs and a second archive audit.
See the [independent PR receipt](https://github.com/GProcess/universal-engine/pull/156#issuecomment-8227633932)
and [main closure](https://github.com/GProcess/universal-engine/pull/156#issuecomment-8227759521).
This is a trigger/job-count baseline, not a timing or billing measurement.

- A: one ordinary task branch/PR, guarded correction of the same ref,
  batched edits and evidence in the PR conversation.
- B: opt-in development branch lane; the ordinary lane has no automatic
  preflight. An existing exact ordinary PR suppresses the diagnostic
  workers. Targeted host checks include the Windows checkpoint test
  that the earlier host-disabled MSVC preflight omitted. The same
  opt-in branch is used for integration, not copied to another ref.
- C: retain exact-source receipts and retry only applicable failed jobs
  or workflows on an unchanged candidate, respecting attempt-specific
  artifact dependencies. A new source candidate still requires full
  integration; broader reuse is explicitly not enabled.
- D: retain all five independent exact-tree main assessments and
  original audited artifacts, avoid rebuilds for valid equivalence,
  avoid repeated polling and receipt-only commits.

For future cross-candidate per-job reuse, a conservative proof must
bind the successful original provider attempt, exact tested Git
objects, trusted workflow and job role, transitive source/header and
generated inputs, external dependencies and toolchain/environment
identity, configure/compile/link flags, test inventory and contracts,
and required original artifact provenance. A source path allowlist or
unchanged test names alone do not prove this equality. Unknown,
changed, missing, expired or ambiguous inputs fail closed. No old
success may masquerade as a protected pass for changed source. Retain
independent packaging builds and byte audits where applicable. Do not
introduce production cross-run compiler caches or a general dependency
tracker for this increment.

Qualify the new route and host selection with positive/negative
controls and the actual hosted opt-in preflight on the same candidate
used for the protected PR. Observe ordinary branch suppression and
post-PR routing during normal future work rather than create artificial
test branches or force extra builds. Measure actual triggers, job
counts, native builds, wall-clock and runner execution separately.
Do not declare unobserved savings or cross-candidate reuse proven.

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

## First measured candidate

Exact head 51f1db66ef20e365c75ea08ee632412e30fc1545, test merge
8f89fa2b988b638c712e51f23f2153c3d99f7a85. All 27 jobs succeeded:
CI 51201795496, Sanitizers 51201795396, Distribution 51201795418,
Qualification 51201795464. The 5/5 original provider ZIPs and 11/11
inner archives were independently byte-audited against Task 067:
inventories 5/165/223, portable sources 3/159/216, correct clean revision,
same-platform and library-only parity, and changed roadmap Git blob
c824226d966f2cc077770f27a0870456f717b7d4.

| Worker | Seconds (job log span) |
| --- | ---: |
| MSVC options | 337.200 |
| MSVC benchmarks | 337.886 |
| GCC options | 206.228 |
| GCC benchmarks | 202.413 |
| Clang options | 195.099 |
| Clang benchmarks | 202.237 |

Worker-to-aggregate qualification log span 345.267 seconds versus
approximately 838.386 seconds for the previous slowest job, about 58.8%
lower. Aggregate qualification runner execution excluding impact jobs:
1483.418 versus 1757.776 seconds, about 15.6% lower. Both are observational
shared-runner measurements, not controlled hardware benchmarks. All workers
selected three build jobs. No benchmark workloads or allocation tests removed.

## Second increment: deterministic development and evidence helpers

- Local formatter supports a conservative exact Git-base differential; changing
  formatter/attribute configuration selects the full tracked file set. CI always
  uses the full reference formatter.
- `.github/scripts/qualification_inventory.py BASE CANDIDATE` emits JSON
  with exact commit/tree identity, path-level modes, line counts and hunk ranges,
  and source-only equivalence. It deliberately does not grant native proof reuse.
  Existing impact classification still requires full qualification for code,
  build, CI, packaging and unknown inputs.
- `.github/scripts/build_audit_manifest.py REVISION PROVIDER.json GENERATED.json MANIFEST.json`
  constructs the manifest from Git objects and the canonical explicit package
  inventory, without executing candidate CMake or opening candidate archives.
  Provider metadata is independently obtained from GitHub Actions. Generated
  CMake text requires independently qualified per-platform SHA-256 reference
  values; no generated text is silently exempted. Never reuse these values
  after relevant build/template/toolchain changes without fresh reference evidence.
- The archive verifier can validate platform-specific generated text without
  treating it as portable source. The policy tests exercise malformed paths,
  duplicate paths, special members, source mismatch, inventory mismatch,
  missing generated references, exact Git changes and refusal of ambiguous refs.

Cache reuse across runner trust boundaries and independent Release build
elimination are not authorized by these helpers. The remaining experiments
must demonstrate exact input/toolchain provenance and real gains; until then
all native pre/post checks and independent distributions remain mandatory.

## Cache and measurement experiment

Options workers probe a fresh, runner-local ccache only if the existing image
provides both tools. No downloaded cache, remote cache backend or cached
qualification objects. An observed preprocessed cache hit, identical cold/warm
object and executable result, and transitive-header invalidation are mandatory
for a successful probe; unsupported or unavailable cache results confer no
qualification proof. Tool executable SHA-256 values and cold/warm times are
reported. This is a feasibility probe, not full-workload cache qualification.

`.github/scripts/measure_workflow.py LOG...` emits individual and aggregate
job log spans and their observed wall span. It refuses missing log evidence
and does not invent queue or billing durations. Existing phase timings remain.
Production compiler caching and elimination of independently built configurations
remain conditional on actual full-workload measurements and applicable proof.

## Provider receipt

`.github/scripts/provider_receipt.py` obtains exact successful run attempts,
all named job results and original artifact IDs/digests through the read-only
GitHub REST API, independently of the artifact contents. It validates PR
merge-tree or main-push source identity using the local trusted Git objects.
It can optionally download original ZIPs and verify their provider SHA-256
before writing them. Supply the five explicit run IDs, head, source revision,
event and repository; see --help. An existing read-only GH_TOKEN can be used
when necessary; credentials are not stored in receipts or forwarded to signed
storage URLs. Provider metadata and independent generated-text references feed
the ordinary manifest builder. The receipt also records the two CI
Applications artifacts for separate inspection with
[the Applications verifier](../.github/scripts/audit_applications.py).
The original ZIPs feed the audit. No successful
provider status alone proves source/byte integrity. Local verifier execution
remains independent from candidate CI. A changed workflow matrix must update
the explicit receipt policy and its tests; unknown job inventories fail closed.

## Third increment: bounded same-job compilation reuse

Second candidate 8fc0cace41cc836ebf6a19364558b9cce6333276 / test merge
216938feb93d9e689c4e76926f1399bb81c35224 passed 27/27 jobs and all 11
archive byte checks against the previously qualified first candidate.
All nonbinary contents except build metadata were identical. Independent
GCC runner kernel versions differed (7.0.0-1018-aws and 7.0.0-1020-azure);
the audit now compares every other metadata field exactly between normal
and library-only builds and still validates both kernel-version fields.
Normal profile metadata remains byte-identical within one package operation.

The second measured qualification log span was 436.353 seconds (48.0%
below the old 838.386-second baseline). The MSVC local ccache probe
reported 4.902 s cold, 0.069 s warm, one preprocessed hit, and header
invalidation. GCC/Clang cache probes reported the tool absent. This is
not a full-workload cache speedup.

Only options workers may use a freshly created runner-local compiler
cache for the without-app and library-only builds after a real control
passes. The signed Ubuntu package may provision a missing Linux cache
on a disposable runner. No shared or restored object cache, remote
storage, hard links, relaxed compiler identity or direct mode. The
compiler-content check and preprocessed input include actual flags and
transitive headers. Controls reject prepopulated storage and test
header/flag changes. Unsupported or absent cache means direct builds.
Record per-configuration timings and hit statistics. Preserve fresh
independent normal Release/distribution, sanitizer, mixed ABI and
benchmark builds, extracted SDK and runtime checks and full pre/post
qualification. Cross-run object reuse and native proof reuse beyond
the existing governance-only impact policy are deliberately excluded
until stronger trust/provenance evidence is available. The same-job
cache deduplicates compiler work, not independently configured checks.

## Closure

[Full integration qualification](https://github.com/GProcess/universal-engine/pull/62#issuecomment-7995986010) at 44c49ad19991de2c8a22be7f423072ac1e421ef5: 27/27 post-integration jobs, five outer and eleven inner archives audited, observed qualification log span 398.786 s versus 838.386 s baseline. The qualified scope is closed. Cross-run object cache, elimination of independent distribution builds and broader native proof waiver remain deferred; no qualification reduction. Round 64 is authorized.

## Development iteration lane — 2026-12-28

The maintainer approved [issue #138](https://github.com/GProcess/universal-engine/issues/138)
after repeated Task 100 formatting, inventory and shard corrections. Task 100
[closure](https://github.com/GProcess/universal-engine/pull/137#issuecomment-8152089111)
is the exact baseline. Intermediate candidate 9ccdf4a had five authenticated
Windows OpenSSL producers with execution spans 859, 960, 699, 876 and 748
seconds (4142 runner-seconds total, not wall time). Existing per-ref
cancellation is already active.

The first candidate adds a push-only development lane on dev/** branches.
It runs the pinned formatter with a real refusal/fix control, existing
policy unit tests and new conservative classifier, exact CTest selection
and allocation-shard controls. Boundary inputs select the two bounded
data tests and the paired boundary programs on GCC and MSVC. Changes
only to the benchmark partition select actual Ninja graph verification,
allocation-test target builds and exact allocation CTest selection on
MSVC. Unknown or mixed native/build/CI changes select the broad GCC
Release build, benchmark qualification and CTest regression, plus the
targeted MSVC check. Host/remote interaction is disabled only in targeted
development builds; no claim of full equivalence. Policy/test and
documentation-only profiles do not run native builds. All profiles
require exact checkout and cumulative merge-base classification.

Before integration, verify live development jobs and negative controls,
compare actual durations and retain full five-workflow qualification on
the PR and main because this is a CI policy change. No automatic
promotion, cache, artifact transfer or change in protected checks.
OpenSSL deduplication and broader evidence reuse remain separate
conditional experiments under issue #138.

## Exact-candidate OpenSSL sharing — 2026-12-28

The first development lane [closed on main](https://github.com/GProcess/universal-engine/pull/139#issuecomment-8154974630).
The second candidate retains one authenticated source builder in CI and uses
four Linux resolver jobs in first-attempt same-repository automatic
qualification. Preserve original provider run/attempt/artifact/digest;
check exact head/base/tested merge and actual impact and producer success.
Original source/signature/primary key/build flags, manifest and actual kit
bytes remain independently checked in each resolver and Windows consumer.
No transfer of installed SDK or distribution outputs; all five full
workflows and required identities remain. Manual, fork and subsequent
attempts use independent same-run authenticated builds. Unknown, incomplete
or ambiguous provider identity is rejected; discovery waits at most 20
minutes before failure, no unsigned fallback. Rerun all jobs to rebuild
independently when necessary.

Unit controls cover wrong event/source/base/merge, ambiguous provider runs,
stale attempt, failed/duplicate jobs, malformed/missing/duplicate or expired
artifact identity, wrong impact log and wrong consumer receipt. Existing
same-run byte/tamper tests and independent probe controls remain mandatory.
Measure actual source-build count and duration, resolver waits and aggregate
runner time; reduction from five source builds to one is the target, not
yet a measured result. No cross-candidate or cross-run compilation cache.

## Scoped cross-run development cache experiment — 2026-12-28

The previous OpenSSL increment is merged in PR 140; exact-main closure remains
separate. This experiment runs only on `dev/ci-cache-experiment`, in addition
to the existing independent development checks. Do not enable a shared
compiler cache in protected qualification. Compare independent direct GCC
Release builds of two real boundary test targets with fresh/cached builds
at the same path, exact object and executable bytes and repeated CTest.
Existing header/flag invalidation and warm-hit probe must pass; corrupt an
actual result entry and require recompilation with identical output.
Transfer only bounded cache result files (not configuration or executable
scripts) in the original provider artifact, from the exact previous successful
same-branch automatic push, first attempt, matching tool/policy identity.
Check unique provider/job/artifact, outer SHA-256, inner per-file digests,
safe regular files and exact identity before import. No alternate source,
restore prefix or cache service fallback. Independent cold output comparison
is mandatory even after a valid import: provider provenance and ccache
checksums do not prove compiler correctness or resist a malicious authorized
producer capable of generating internally consistent entries.
No cached executable is tested before exact cold comparison succeeds.
Measure build times, cache hits, artifact overhead and limitations; no
cross-run production or integration cache enabled. First push establishes
a cold/warm baseline; a later controlled fast-forward tests actual import.

### First cold/warm baseline and controlled transfer

The OpenSSL experiment [closed on main](https://github.com/GProcess/universal-engine/pull/140#issuecomment-8158414787).
Development candidate `dde64a494d6c1045dbb7df87beb2cd926e5a20ef`,
run [52346385579](https://github.com/GProcess/universal-engine/actions/runs/52346385579),
cache experiment job 161902647039, produced seven ccache 4.9.1 result
entries. The corrected result-path grammar follows the upstream
base16/base32hex digest representation. Independent cold build: 3.828 s;
first cached build: 3.732 s, zero hits; warm build: 0.426 s, seven hits.
All nine observed object/executable hashes agree and the three CTest
invocations passed 2/2 each. Header/flag invalidation and real corrupted
entry rejection/recompilation passed. These are build-only timings on
two GCC Release targets, not a measured full engine speedup.

Original artifact 18070378238: 66,307 bytes, outer SHA-256
`fd52e6c06cbdd268109b0fb35f1b471f51faf2a2d08a11c565b6b26b8e41d16a`.
Inner cache ZIP SHA-256
`76b1056e986f5b00faae8e05b85cc6836e3cbb891a7d2c2268209652eb0091a5`.
Independent downloaded-byte inspection confirmed exactly seven nonempty
result entries (64,021 bytes total), safe regular ZIP paths, bounded
expansion, exact manifest and per-entry digests, repository, original run,
revision, first attempt and tool identity. No scripts or configuration
imported and no cached object executed in the independent audit.

This documentation-only change intentionally leaves all cache policy,
compiler and build inputs unchanged for a controlled next-run import
test. Promote this experiment ref only after the previous run completes
successfully; verify the original provider identity and actual restored
hits, compare with an independent direct build of the new revision,
and retain all negative controls. Tool or environment differences may
prevent reuse. No protected qualification uses this cache.

### Live provider inventory race — 2026-12-28

PR 141 qualification run 52354274510, job 161929682937, failed
before the primary OpenSSL producer finished: the attempts/1/jobs API
advertised a total count different from its returned list. Keep the
complete-inventory requirement. An otherwise well-formed single-page
inventory (at most 100 records) with fewer returned rows than advertised
is pending, never proof. Retry inside the existing bounded resolver wait;
consumers independently retry that specific transient state for at most
60 seconds between provider checks. Invalid counts, oversize pages,
ambiguous runs/jobs/artifacts, wrong identities, failed authentication,
wrong hashes and missing required evidence are not accepted. Global
provider receipt and integration-equivalence validators remain strict.
Targeted negative controls cover partial, oversized, malformed and
persistent incomplete inventories and immediate refusal of ambiguity.
No change to the original candidate's cache experiment policy or
protected status identities. Stage the correction on a separate development
ref before advancing PR 141; no rerun of an unchanged failed resolver.
