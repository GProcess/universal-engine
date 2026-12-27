# Task 095 — Declarative and Reusable Composition

The maintainer explicitly approved DC-095-01–06.
[Approval](https://github.com/GProcess/universal-engine/pull/129#issuecomment-8122047006).
[Original proposal](https://github.com/GProcess/universal-engine/pull/129#issuecomment-8121601661).
Baseline main `ae606c59bb488736082619de2fda422054796df9`, tree
`d5b1f036a5521971035e01bda3605c0006851c1a`.
[Task 094 closure](https://github.com/GProcess/universal-engine/pull/129#issuecomment-8121601103).
The [M09 plan](m09-task-plan.md) and prior approved host contracts stand.

## Approved scope

- DC-095-01: Separate saved schema-1 plan and run request. Passive
  validation against a selected declared profile; explicit composition
  execution through the optional host.
- DC-095-02: Exact local definition references and contribution/contract
  versions, explicit named data connections and one canonical uint64
  input; reject invalid or unreachable definitions before loading.
- DC-095-03: Reuse M07 sequence, control and recursive execution
  structures with stable private owners, pure equal/less-than predicate,
  explicit loop state wiring and bounded pre-test repetition.
- DC-095-04: Single staged discovery session, independent plan/node/
  producer admission, tracked leases, exact deployment-owned effect
  mapping, explicit call-site authority and current effect checks.
- DC-095-05: Plan limits 64 KiB, depth 12, 4096 SAX events, 64-byte
  keys, 32 definitions, 128 nodes, 256 connections, 512 port and 512
  property occurrences, 64 KiB cumulative identifier bytes, 63-byte
  local names. Request limits unchanged. Execution limits depth 16,
  1024 activations, 512 leaf invocations, 64 iterations per repetition.
  Conservative M07 expansion including both alternatives and the
  terminal predicate/finalizer; one cooperative work deadline.
- DC-095-06: Bounded outcome, failure path and completed counts,
  separately observed effects and cleanup; no partial output, retry
  or rollback. Full applicable qualification and independent audits.

## First implementation increment — typed run request

The private run request has the following exact schema. It does not
load or authenticate the named plan. Version equality with the separately
parsed plan and live deployment selection are later preflight obligations.

```json
{
  "schema": 1,
  "plan": {"id": "demo.plan", "version": "1.0.0"},
  "inputs": {"input": {"type": "uint64", "value": "40"}},
  "timeout_ms": 5000
}
```

Reuse the existing strict SAX input handling, exact lexical rules and
16 KiB/depth-4/256-event bounds. The root is distinct from configuration
and single invocation; no authority or executable association is parsed.
The private plan identity is distinct from contribution and contract
identities. Unit and fuzz controls exercise the new root alongside both
existing roots. No new public contract, dependency, installed profile,
CLI command or product version is introduced in this increment.

This is an incomplete Task 095 candidate. Plan parsing/validation,
M07 adapter and stable associations, session/authority integration,
commands/outcome, integrated negative and resource controls, and full
qualification remain outstanding. Do not merge this intermediate
candidate or claim Task 095 closure on these changes alone.

## Second implementation increment — owned plan and local structure

The schema-1 plan root contains exactly `schema`, `plan` (ID and
version), `entry` (local definition name) and `definitions` (an array).
Each definition has a unique canonical local name and a kind. Sequence
nodes select exact contribution and contract versions; graph nodes name
another definition. Both have an explicit `inputs` mapping for the
required scalar port and a definition-level `outputs` mapping. A source
is either `{"input":"input"}` or `{"node":"previous","output":"output"}`.
Nodes execute in document order; references must target an earlier node.
A direct borrowed-input to outer-output edge is refused, as both M07
execution paths require an owned result.

Conditional and repetition definitions declare a pure equal or less-than
predicate with explicit input and a typed decimal constant. Both children
name sequence definitions and explicitly map their input/output ports.
A repetition body maps its output to the named next-state input, unlike
its finalizer which maps to the outer output. Both alternatives are
checked, including a zero-budget body's structure.

The parser first checks strict UTF-8 framing, bounded SAX events/depth
and decoded key uniqueness, then decodes a temporary DOM into an owned
typed model. It retains neither the DOM nor any borrowed JSON views.
Local structural preflight rejects duplicate names, forward or missing
data references, unknown children, definition cycles and unreachable
definitions; it bounds declared structure and conservatively charges
expanded occurrences. The actual M07 signature, representation,
property, authority and association checks remain mandatory and are
not replaced by this local preflight. There is no native loading,
deployment resolution or execution in this increment. The temporary
DOM's resource costs require the later paired measurement.

Unit and fuzz controls exercise the plan root, typed selectors, reuse,
control shapes, explicit connections and rejection. Existing shared
decimal, version and qualified-ID lexical helpers are extracted without
changing their logic. Correct the two formatting differences reported
by CI for the first candidate. The reference formatter, actual compile
and test results for this new candidate are still outstanding.

## Third implementation increment — passive exact declaration selection

Use a shared selector for Task 094 invocation and plan leaves. Select
one exact contribution and contract version; require the declared
contract to be the canonical live signature/facet association. Validate
the scalar profile and exact shared representation identity across
all declared leaf occurrences, including unselected alternatives.
Refuse unsupported protected mappings and bound leaf property
occurrences before any module is loaded. These are early structural
checks only; the eventual compiled M07 definitions must charge all
applicable port, property and identifier occurrences and conservatively
cover effects and authority. No admission or effect callback runs here.

The M07 check of execution ownership also forbids direct pass-through
of a borrowed outer argument as an owned output. The local expansion
now charges the predicate block plus node and does not charge an
impossible zero-budget body execution; it still validates its declared
structure and selection. Tests cover exact versions, ambiguity,
representation identity, deadline/capacity refusal, expansion limits
and independently empty native-entry marker. Fix the shared header's
linkage and include plan parsing in the assurance fuzz executable,
with plan/run seeds and a 65537-byte maximum input. All new checks
remain pending actual hosted execution; no preflight qualification
or integration is claimed.

## Fourth implementation increment — passive M07 structural compilation

Construct address-stable private contract owners and actual M07
CompositionDefinition graphs from the exact selected declarations.
Reuse each compiled definition, maintain a separate loop-state output
variant only for sequences referenced as repetition bodies, and use a
host-owned validated boolean representation for predicate graphs. The
private interface conservatively unions effects and authority properties
by exact identity and strongest verification/enforcement requirements;
it does not synthesize child guarantees or issue permission.

Charge retained port, property and identifier occurrences, including
the private generated variants, in addition to the declared structure
and expansion bounds already checked by the parser. Build children
before parents and destroy the stable owners in reverse order. Native
producer bindings, SequencePlan, ControlPlan, RecursiveExecution,
call-site admission and authority, commands and full acceptance remain
outstanding. Tests construct actual M07 graphs with reused definitions,
inspect exact canonical representations and effect coverage, and check
the unchanged native-entry marker. Apply the reference formatter's
reported diff for the preceding candidate. No new test pass or
integration is claimed until the actual hosted results are inspected.

## Fifth implementation increment — executable M07 associations

Build address-stable private executable owners above the compiled
structural graphs. Each sequence node receives one explicit binding
and endpoint from its caller, checked against the exact selected
contribution identity, origin, version and contract facets. Protected
leaves must use protected endpoints without captured authority.
Reused graphs borrow stable child endpoints and explicit step order;
repetition reuses the separately named state-output sequence variant.
The host-owned predicate implements only the two approved scalar
comparisons. Construct actual SequencePlan, ControlPlan and composed
endpoints, then use RecursiveExecution for structural validation and
execution with the approved expansion limits and explicit depth-first
call-site scope arrays. No replacement interpreter is introduced.

All three admission policies are required. The executable does not
issue grants, load modules or own publication leases. A trusted caller
must retain actual leaf leases, endpoint state and the structural
owners until dependent results are destroyed, and provide current
scope/admission policy. Local test endpoints exercise the bounded
repetition acceptance case (40, 42, 39), missing scope/admission,
deadline refusal and independent callback counts without native
loading. These are adapter tests, not live session or authority
qualification. Live native publication dispatch, grant issuance and
revocation, command/outcome integration and full acceptance remain
outstanding. Hosted compilation and tests for this increment are
pending.

## Sixth implementation increment — live lease and call-site scope ownership

Acquire one tracked lease for every selected leaf from one already staged
Discovery visitor. Compare exact binding, origin, version, kind and
contract facets against the passive selection, sharing that check with
the executable compiler. Partial acquisition releases owned leases.

Build the explicit recursive scope shape in depth-first execution order,
including separate body and finalizer arrays and separate graph
occurrences. An impossible zero-budget body has a structurally sized
empty scope; it does not request authority for impossible work. Validate
the M07 scope shape and every endpoint association before asking the
deployment for approval. Each executable protected call site owns its
own controlled grant, bound to the exact operation and requirement with
zero delegation and expiry capped by the work deadline. Explicit
revocation and destruction revoke all grants, including on partial
issuance failure. The scope owner borrows stable operation owners.

Tests acquire real staged leases, reject a mismatched origin and use
the generated empty scopes in the pure repetition control. Protected
scope behavior and live native dispatch, plan/node admission, session
outcome, commands and full acceptance still remain outstanding.
Apply the exact formatter diff of the preceding candidate. Hosted
compilation and test evidence for this increment remain pending.

## Seventh implementation increment — one native session and live admission

The composition runner checks the exact request identity, selects and
compiles the declared plan, and requires independent trusted plan and
node admission in addition to the existing producer admission. The
plan is admitted before staging. One Discovery visitor acquires all
declared live leases, builds the private endpoints and issues explicit
call-site scopes. The environment is busy throughout execution and
supports revocation of the active composition scope.

A private application-only friend adapter reuses NativePublication's
guarded dispatch and the existing ProtectedEffectAccess of the M07
invocation. The two installed headers change only private internals;
there is no new public callable API or ABI. The guarded dispatch
rechecks trust and producer admission, then current authority before
producer entry. Each protected effect uses the same mediated access
and the existing exact mapping; no scope is captured by an endpoint.
A producer call can enter its mapped effect at most once. Independent
producer and effect counts, first failure and cleanup are observed,
and no result or borrowed association survives the visitor.

Isolated native tests exercise the 40-to-43 repetition, one protected
call, revoked authority and denied plan admission with independent
native entry and effect counts. The preceding candidate's reference
formatter diff is included. This changes critical private dispatch
and requires full V1 and distribution qualification. Bounded complete
failure/iteration reporting, CLI integration, all acceptance and
resource controls, actual hosted results and independent audits remain
outstanding. Do not merge this intermediate candidate.

## Eighth implementation increment — isolate the native test fixtures

The seventh candidate compiled across the six primary compiler/build
configurations, but the new composition acceptance assertion failed in
each. Distribution and Qualification succeeded; CI, Sanitizers and
Quality assurance failed. The test runner retained the deliberately
failing child module selected by the preceding partial-activation mode.
Select the child and digest independently for every mode instead.
Keep the expected execution and effect assertions unchanged and print
the observed bounded counters and marker on unexpected outcomes.
Address the MSVC C6011 finding with an explicit guard before the
compiled-definition dereference. Apply the preceding exact formatter
diff. The correction requires actual hosted requalification; it is
not proof that no additional native-session defect exists.

## Ninth implementation increment — command boundary and bounded progress

Expose the approved validate and compose command shapes. Read the typed
run request separately and start its monotonic budget on command entry,
before reading the plan or optional configuration. Validation is passive
against the declared profile and structural compiler, with no environment
start, trust decision, activation or permission grant. Composition uses
one existing runner and emits one record. Keep the original invoke
record unchanged. For the new commands include structural validity,
completed producer leaves (excluding host predicates), completed loop
iterations, producer/effect counts and a bounded numeric failure path.
Control child positions are 0 for predicate, 1 for body/true, and 2 for
finalizer/false. A sequence failure appends its node index when present.

Collect progress using private M07 observation without adding a public
callable API or changing the existing public result structures. Counts
include successful M07 work reported by returned child outcomes;
unreturned child progress after an exception is not inferred. Effect
counts remain independent of successful invocation counts. This is
critical installed-header work and requires full qualification. Exact
cross-process output, complete acceptance, fault and resource controls
and hosted evidence remain outstanding.

## Tenth implementation increment — cross-process saved-plan controls

Add exact output and independent native marker tests for the same
saved repetition across validation and three separate process runs.
Exercise explicit graph reuse, both conditional branches, two
producers, distinct protected scopes, missing/invalid/expired
authority, node and producer denial, effect exceptions and failure
after a completed effect. Production-host refusal controls cover
argument order, separate document roots, missing profiles, config and
the exact 64 KiB plan boundary. Preserve the existing invocation
record tests. Classify returned M07 admission and output validation
phases without overwriting an earlier native failure. Full hosted
evidence and resource/fault qualification remain outstanding; no
acceptance result is claimed yet.

## Eleventh implementation increment — resource controls and operator guide

Add allocation-injection probes for both new document roots alongside
the existing host JSON and invocation probes. Compare private adapter
executable setup and execution against an explicit direct M07
repetition, using identical precompiled graphs, local scalar endpoints,
input and successful output. Require positive, balanced measured C++
allocations and report requested bytes; time 15 alternating samples in
the separate timing executable. Parsing and native module lifecycle
are excluded from the paired workload and have separate probes.
Document the saved plan, run request, passive validation, limits,
progress and scope semantics in the host build guide. These are new
test and measurement controls, not measured evidence until executed.

## Twelfth implementation increment — literal bounded record formatting

The CLI acceptance candidate failed GCC and Clang builds on the generic
nonliteral format helper under the existing format-security warning.
Use only fixed snprintf format literals, separately check numeric
append lengths, and copy constant punctuation within the same bounded
buffer. Do not suppress the diagnostic. Apply the preceding exact
formatter changes, verified against the current hunk contents.
The corrected native fixture candidate passed all four Linux compiler
configurations; Windows preparation was interrupted by a cancelled
OpenSSL dependency job. Neither proof qualifies the new revision.

## File budgets and allocation-safe plan decoding

The shared regular-file reader originally refused the plan limit itself,
even for an empty file. Permit the exact plan budget alongside existing
smaller read limits. Keep configuration and both request callers at
16 KiB. Check both commands at 65536 and 65537 plan bytes and exercise
oversized requests and configuration alongside a full-size plan.

The earlier second-pass vendor DOM is superseded. Injecting allocation
failure during its non-throwing destructor terminated the process while
reserving the temporary destruction stack. Keep the pinned JSON lexer
and use one SAX pass to retain only objects, arrays, unsigned integers
and strings. The private fields own their decoded keys and values.
Only the current container grows while parsing. Its open ancestors are
stable, and nesting is bounded before a child container is added.
Destruction needs no additional allocation. The existing typed decoder
still checks exact fields, lexical forms, references and expansion.
The allocation probe continues to inject every observed allocation.

Extend isolated process controls to cover depth 16 and 17, an unavailable
offer in an unselected branch, invalid native finalizer output, failure
at the second occurrence after a completed effect, and failed cleanup
both alone and alongside a primary failure. Exact hosted results and
independent distribution receipts belong to the PR qualification record.
