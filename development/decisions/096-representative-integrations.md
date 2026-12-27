# Task 096 — Representative Functional Integrations

Maintainer explicitly approved RI-096-01–06 (all A) on 2026-12-27,
conditional on Task 095 closure. [Approval](https://github.com/GProcess/universal-engine/pull/130#issuecomment-8127799627);
[proposal](https://github.com/GProcess/universal-engine/pull/130#issuecomment-8127450233);
[closure](https://github.com/GProcess/universal-engine/pull/130#issuecomment-8128023224).
Baseline main `5a32fcf98c3b7924000a6a3d6c9cb2e3f9b39cf8`, tree `c5b1acc4287999369f1e2483528d7692d8903892`.
Existing OP, HA, DL, IC and DC decisions remain binding.

## Approved scope

- RI-096-01: Independent useful scalar producers, native ceiling 4 KiB
  block count and external checked capacity bytes, with a saved mixed
  sequence and separately mediated optional receipt.
- RI-096-02: Explicit optional immutable trusted deployment, off by
  default; no automatic discovery of executables, path input, trust by
  digest alone or default grants. Normal installation belongs to 097.
- RI-096-03: Common bounded catalog with exact associations and separate
  native leases and external session ownership. Passive operations do
  not activate. Reuse M03/M07 and the existing V1 process protocol.
- RI-096-04: Independent launch, endpoint, session, invocation, plan/node
  and live effect approvals; optional bounded no-overwrite receipt in a
  preselected target, never an arbitrary user-supplied path. Trusted
  children are not sandboxed.
- RI-096-05: Preserve native schema-1 output semantics. Explicit opt-in
  schema 2 for external/mixed results with transport-aware certainty,
  bounded counts and failure paths. One deadline; no retries, rollback
  or hard synchronous launch/cleanup deadline.
- RI-096-06: Real independent producers, cross-source composition, refusal,
  overflow, wire and cleanup controls, paired resource evidence, full
  applicable qualification and archive audit. No release/version change.

## First increment — independently built capacity producers

| Contribution | Contract (1.0.0) | Operation |
| --- | --- | --- |
| `ue.capacity.block_count` | `ue.capacity.bytes_to_blocks` | Ceiling division of bytes by 4096, including zero and UINT64_MAX. |
| `ue.capacity.byte_capacity` | `ue.capacity.blocks_to_bytes` | Checked multiplication of blocks by 4096, refusing overflow. |

Both use the exact V1 pure scalar profile, kind
`ue.capacity.operation`, required uint64 input and output.
Canonical shared representation and production profile are not yet
installed or enabled. The native producer is a separate C11 shared
library using only the established C ABI. The external producer is a
separate C++23 executable using the existing frame and local endpoint
SDK, not a second protocol implementation. It accepts only the inherited
endpoint bootstrap, negotiates one exact declared offer, rejects
malformed, wrong-direction, wrong-ordinal and non-increasing requests,
and returns a correlated failure for unrepresentable multiplication.

The initial test links the native ABI directly and separately exercises
the external producer through ExternalSession; it checks independent
instance lifetime, exact output, extrema, output preservation on
refusal, explicit test admission, correlated overflow failure and
cleanup. It is not evidence of production trust or the complete
mixed host invocation. Both targets are currently test-build-only,
with no package membership change, no enabled profile, no default
host behavior change and no public SDK change. Targeted builds/tests
and full qualification remain outstanding.

## Remaining implementation

Integrate exact common declarations, heterogeneous catalog staging and
private dispatch with stable owners. Establish the optional deployment
and actual trust evidence, define and document explicit schema-2 grammar
and outcome before integrating external/mixed commands, implement the
approved protected receipt and prove all positive/negative controls.
Complete combined saved/reloaded host scenario, resource measurements
and full applicable qualification before ready/merge. Do not merge this
incomplete increment.

## Second increment — external declaration and catalog staging

The private deployment profile now includes explicit external sources with
separate preparation, transfer and session policies. Combined inventory
bounds, exact declared selection and duplicate contribution/origin checks
apply across both transports. Prepare external specifications before native
load; stage native dependencies, then external sessions, matching every
negotiated entry to the expected identity, version, kind, origin and exact
canonical contract. Only the complete catalog reaches the visitor. Drop
catalog borrows, close external sessions in reverse order, then retire
native modules. Track external execution and cleanup separately. Existing
schema-1 invocation/compose and activation refuse external profiles before
launch; passive list and validation can inspect declarations. An explicit
private discovery mode is exercised by the producer test only. No external
call dispatch or schema-2 command exists yet. The initial CI identified a
strict CTest inventory mismatch; add the exact new host-only test name to
the qualification inventory without weakening the gate. Compilation and
runtime qualification of this increment remain outstanding.

## Third increment — explicit outcome schema and direct invocation

The operator request document remains schema 1 and transport-independent.
For `invoke`, the exact optional suffix is `--outcome-schema 2` after
all existing arguments (including optional config). Only the exact suffix
opts in; all other existing argument and refusal rules remain. The default
schema-1 output remains byte-identical and refuses external profiles.
Schema 2 retains the schema-1 fields and appends the following fields in
order: `external_code_may_have_run` (boolean),
`external_cleanup_unconfirmed` (boolean), and `external` (object with
`not_dispatched`, `confirmed_failure`, `confirmed_success`, and
`indeterminate` nonnegative counts, in that order). The native
`producer_called` field always means actual native contribution callback
entry; no remote callback entry is inferred. Counts record outcomes of
attempts submitted to ExternalSession; preflight refusal and failed
session staging are not attempts. A confirmed remote success can coexist
with a local validation failure or an expired deadline. No partial output
is returned on failure. Cleanup uncertainty is independently observable.

Direct external invocation validates the declared binding and scalar,
performs a prelaunch operation admission, uses the exact owned session,
and rechecks operation and session admission at dispatch. Protected
invocation reuses the existing exact host-owned grant and effect access;
session effect admission is separate. One deadline is shared with
negotiation and transfers. No retries or sandbox claims. The explicit
schema-2 suffix and counters will extend to compose after its mixed
execution adapter is implemented. No production deployment is enabled.

## Fourth increment — composition dispatch

The same exact trailing outcome-schema opt-in now applies to compose;
validate remains passive with schema 1. Its existing bounded M07
structural/execution graphs, plan/node admission, site-specific authority,
failure path and counters are reused. Each stable leaf holds a tracked
native lease or a borrow from the enclosing owned external session. A
protected external leaf reuses the already-issued exact M07 operation and
scope through ExternalSession's existing protected invocation boundary;
no grant is minted by the adapter. The nested boundary repeats applicable
contract/authority validation and copies the validated scalar into the
M07 output writer. Its cost must be included in the paired measurements.
Native callback and external transport counts are independent. The four
external counters accumulate within the existing maximum leaf-invocation
budget; no raw remote diagnostics or partial outputs are exposed.
After explicit cleanup, schema 2 checks the shared deadline again and
suppresses late outputs. The new tests exercise an external-only sequence
and a second-leaf overflow using M07. A real mixed native/external saved
plan, production deployment, protected receipt and full qualification
remain outstanding; no claim of completion or new SDK surface.

## Fifth increment — independent mixed command fixture

Canonical capacity definitions now share one stable private representation
and exact versioned directional contracts. The separate test host links
neither producer; an isolated CMake launcher establishes its fixed test
artifact inputs and invokes the ordinary command parser. The saved plan
converts 4097 bytes to two blocks then to 8192 bytes using both actual
producers; zero and maximum-input overflow are also specified as tests.
The legacy schema-1 refusal and passive validation are covered. The
fixture assumes the isolated trusted runner/build and import environment,
not a production trust guarantee. Artifact digests are computed by the
launcher, the native loader checks the protected bytes, and the launcher
checks the artifact bytes remain unchanged. No general deployment or
installation is authorized by these test-only inputs. Actual production
profile, protected receipt and full execution evidence remain outstanding.

## Sixth increment — bounded protected receipt

The external producer also declares a protected scalar record offer. It
requests exactly one correlated host effect, receives only a scalar reply,
and never receives a filesystem path. The private receipt operation writes
one bounded decimal capacity report to the deployment-preselected target
using CREATE_NEW on Windows or O_CREAT/O_EXCL/O_NOFOLLOW on Linux. It
never overwrites, deletes, retries, or claims disk reservation/durability.
The caller must independently establish trusted control of the parent and
admit the exact target at effect time; the primitive itself is not a trust
provider. A failed write/close after creation may leave partial bytes.

The test-only host exercises a saved three-leaf plan, independently
checking file absence on grant denial and effect-time session denial,
exact receipt bytes on success, and preserved existing bytes on an
attempted overwrite. No production trust or installation claim is made.
Actual execution evidence and the optional real deployment policy remain
outstanding.


## Seventh increment — explicit protected deployment

The first concrete production policy is restricted to nonprivileged
glibc Linux with administrator-protected fixed paths and exact
independently approved artifact digests and approval manifest. The
administrator is responsible for trust in the launcher, local mounts,
imports and process ownership; the runtime additionally checks protected
ancestry, artifact hashes and current identity stamps, and refuses an
unknown deployment. This is intentionally not an automatic provisioning
mechanism or an assertion that hashes prove provenance. Windows test
and V1 behavior remain supported; the concrete opt-in is refused until
a corresponding protected Windows environment policy is established.
The default build/package inventory is unchanged, and a separate
Linux policy-control build checks absence of approval. The optional
receipt requires independent manifest approval and a private preselected
directory, with current checks at effect time. No production positive
execution or administrator provisioning evidence is claimed yet.

The exact GCC Debug job 161292490919 at the previous candidate
0ac7ba24bc46b8937e6f2d546036853363b00775 passed all 103 CTests including
ue.capacity_producers and ue.capacity_mixed (including protected receipt).
Apply the exact reference formatting diff from job 161292491062 as part
of this grouped increment. The connector-only environment has no usable
checkout or pinned local formatter; the new candidate requires current
format/build/test and all applicable final qualification. No reduced
coverage or cross-candidate qualification transfer.

## Eighth increment — grouped qualification controls

Correct the typed metadata result in the new Linux deployment, identified
by GCC and Clang build logs of 3945ee4; apply its exact formatter patch.
The separate fault producer is compiled only for tests. A valid catalog
followed by interruption, malformed frame or wrong request ID must yield
one indeterminate external outcome and no output, with explicit cleanup.
Add a disposable hosted GCC Debug positive policy control using the same
deployment source and test-only independently generated pins, protected
root-owned fixed location and manifest. Only the test administrator
copies files as root; the host and producers run nonprivileged. The test
must refuse missing approval, writable and altered artifacts, and verify
the actual mixed sequence and exact protected receipt. It is not a
production provenance claim or installation procedure.

Add separate timing/allocation executables for the same external V1
scalar session lifecycle versus private host invocation, 15 alternating
samples at three inputs, with setup excluded, exact results and cleanup
checked, and first-allocation failure control before launch. Include
both operations in the existing qualification role inventory. Child
allocations and OS allocations are not measured by C++ instrumentation.
This is direct external invocation evidence, not yet a full mixed-plan
or controlled local performance measurement. All new evidence remains
pending actual execution; no weakened gate or inherited success.

## Ninth increment — exact diagnostic correction and late outcome controls

The prior candidate 124cf10 failed formatting in two files. Apply its
exact formatter patch after checking all old hunk bytes. The authenticated
Clang analysis artifact 17996644179 (SHA-256
`557ceaf2a806d336cd8190ddc328f72040d20f54e27aa1af256d5bfa2ba89df3`)
identifies both unexpected failures as missing ResolveExplicit declarations
in the two benchmark roles. Add the direct ContributionResolution include;
do not weaken the analyzer or add a diagnostic allowance.

A serial test-only clock expires on the host observation after final
external invocation admission, without changing the real V1 transport
deadline. The expected terminal success count survives while the late
output is suppressed. A separate fault-only child accepts a protected
effect reply then exits without a terminal result. The test observes the
exact receipt remains, one completed effect, one indeterminate external
outcome and no published output. This is not a rollback or a confirmed
remote callback receipt. No new fault switch is compiled into the actual
producer. Current runtime verification and full qualification are pending.

## Hosted policy launcher correction

The prior GCC Debug job 161301255888 at 124cf10 passed the producer
fault controls, but the positive deployment test failed to expose a
profile after provisioning. The initial refusal reason was not recorded;
no specific runtime policy defect is established. Use a minimal explicit
launcher environment (LC_ALL=C, fixed working directory) for hosted test
commands, independently check protected ancestry and installed artifact
metadata/bytes, and add a passive initial-gate diagnostic only in the
positive test-pin executable. Check refusal of an inert LD_ environment
entry. The production gate order and fail-closed behavior are unchanged;
no shared runner directory permissions are altered. A further exact-head
successful positive policy test is required. This correction is based on
a completed failing test, not a speculative reduction of qualification.

## Tenth increment — protected ancestry and cleanup control

GCC Debug job 161306332510 at 3657108 completed the build and producer
controls, but the positive deployment test correctly refused the runner's
`/opt` directory (root-owned mode 0777). Do not relax permissions or
change shared runner ancestry. Use the fixed administrator-controlled
`/var/lib/universal-engine-capacity` path instead; verify each ancestor
and the exact artifacts as before. The test verifies the new ancestry.
The V1 session negotiates admission twice (before and after its catalog);
accept repeated admission only for the exact same already-approved child,
not a replacement child. This is a separate defect found by source review.
Apply the exact formatter patch from 161306332549. Benchmark-only builds
also require their independently built producer target.

The Linux-only cleanup negative control deliberately violates exclusive
collection for the exact fault-only child, after a confirmed scalar
response; the host must suppress output and report confirmed success
plus unconfirmed cleanup. The child exits immediately after its result,
no arbitrary child or PID is collected, and the observation is bounded.
A separate local probe of the unchanged, previously qualified SDK archive
with GCC 14.2 verified `ECHILD` after independently collecting its own
nonprivileged test child; this is mechanism evidence, not candidate
qualification. No production fault flag, new SDK API or rollback claim.
The earlier late-result/late-effect controls passed Clang Debug on fc09bd5
(103/103); all four Clang analyzer shards and aggregate passed on 3657108.
Retain exact-revision receipts. Current execution remains pending.
