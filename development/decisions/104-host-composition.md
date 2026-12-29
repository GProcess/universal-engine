# Task 104 — Host and composition integration

The maintainer approved [HC-104-01 through HC-104-05](https://github.com/GProcess/universal-engine/pull/144#issuecomment-8184913522)
(all A) on 2026-12-29. The [approved proposal](https://github.com/GProcess/universal-engine/pull/144#issuecomment-8184724211)
defines the exact scope. [Task 103 closed](https://github.com/GProcess/universal-engine/pull/144#issuecomment-8184716824)
at `a7c9daabf81beb29266dcb65d69ce4ec71d3d9a9`.
Preserve 1.1.0, existing scalar commands, optional runtime and ordinary
installed profiles.

## Development increment

This branch is not a complete Task 104 candidate. The first independent
increment introduces private, allocation-free canonical padded Base64
encoding and decoding of bounded frame bytes, and checked cumulative
traffic and operation accounting. Refusal leaves caller storage unchanged.
Textual decoding alone does not establish a valid UEBF frame, route,
association or grant. The caller must enforce those separately before
activation or dispatch. The codec is not yet exposed by a command.

The host tests exercise independent encoding vectors, round trips, maximum
sizes, malformed encodings, unused bits, overlapping storage, atomic refusal
and exact traffic and operation ceilings. These are intended controls, not
a claim of successful execution.

## Request grammar increment

Reuse the existing text-only SAX reader and exact document limits. Schema 2
invocation requires an explicit `route` (native, external or wasm), the
existing contribution and contract identity/version objects, one input of
type `uebf_base64` and the existing timeout field. A schema 2 composition
request instead selects the exact plan identity/version and has no route
field. Both own the decoded frame bytes. Structural frame and payload bounds
are checked during parsing; association, representation version and authority
must still be checked against the selected deployment. No CLI command uses
this grammar yet. Keep schema 1 strict and unchanged.

## Typed plan grammar increment

Schema 2 uses the existing plan identity, entry, definitions and named
input/output ports. Each definition is a nonempty sequence. A node selects
an exact route/contribution/contract, a reusable definition, or an explicit
adapter with its ID, version, semantic and representation endpoints and
lossless preservation policy. Each input must name the immediately
preceding output (or the outer input at the first node); the definition's
output is its last node. No scalar predicate, arbitrary graph, skipped
value, implicit conversion or loss is admitted. Reuse the depth-, event-,
identifier-, port- and connection-bounded parser. Expand ordered leaves
to stable indices, refusing cycles, unreachable definitions and over 64
expanded leaves. The resulting plan is not yet a deployment selection.

## Passive deployment selection and command-session execution

The private mixed profile describes trusted native leases, independent
external processes and exact Wasm worker/module deployments. Compare
explicit route, contribution and contract versions, exact adjacent
semantic and representation associations and explicit adapter policy.
Charge a conservative maximum frame pair at each expanded leaf.
Deduplicate required members in first-use order without code entry.

The executor checks the initial association and all host grants before
activation. Stage required members using the existing exchange contracts.
Inspect their admitted catalogues without dispatch, reuse the sessions,
recheck live authority, and alternate the owned request and one scratch
frame. Preserve one deadline and stop token. Record transport outcomes
separately from local publication. Release in reverse order and clear
the final frame length on any failure or unconfirmed cleanup.

## CLI boundary increment

Keep the scalar profile inventory and commands. An independent deployment
may supply an immutable bounded mixed profile to the same host entry point.
List its offers and associations without activation. Only explicit trailing
`--outcome-schema 3` selects bounded invocation or composition. Passive
validation selects the plan schema from the single parsed document.
Schema 3 output has its own 16 KiB limit including LF. Serialize only
closed status vocabulary, observation counters and a successful final
frame. Do not emit intermediate frames, guest diagnostics or user text.
Malformed/mixed schemas and the default empty bounded inventory refuse.

## Integrated qualification controls

The private fixture keeps the ordinary native and Rust echo identities
unchanged outside its explicit host mode. Its record echo association
matches the independent Wasm grouping input; the plan needs no lossy
projection. The optional saved plan exercises native echo, an explicit
identity adapter, independent Rust echo and Wasm grouping. Check exact
independently constructed frame bytes, passive discovery/validation,
denied admission before code entry, live revocation, absent negotiated
offer, confirmed failure, indeterminate peer loss, bad reply, cancellation,
deadline and unconfirmed cleanup. Ordinary host builds run native-only
controls and need no Rust tools or Wasm runtime. Extend the existing
explicit Linux GCC and Windows MSVC Release qualification, keeping all
fixtures outside normal installation and packaging.

Compare passive selection, direct grouping and a complete mixed command
with 128 rows and 64 repeated keys, 15 alternating paired samples after
warm-up, separate timing and host allocation instrumentation with positive
allocation control. The complete command includes setup and cleanup;
these are not isolated transport costs or controlled total RSS evidence.
Task 106 retains the detailed integrated resource accounting.

## Assurance correction

The first ordinary PR candidate passed CI, qualification and sanitizers.
The independent Clang shard and MSVC analysis artifacts from run
52527125488 exposed two exceptional-edge dead stores, an index bound
diagnostic and four excessive stack-frame diagnostics. Preserve the
exceptional dispatch/cleanup classification with local handlers, make
the expansion index check explicit, split the two request command
instantiations, and use one bounded success-only serialization allocation
with a fixed refusal buffer on allocation failure. Move the test buffers
off the stack and isolate independent parser-return checks. No analyzer
suppression or review exemption is added. Requalify the exact correction
before updating the ordinary PR.

The corrected PR candidate passed CI, qualification, distribution,
sanitizers and all Clang analysis shards. MSVC retained one C28020
at the final active-state write after recursive expansion. Bind the
checked array element once before recursion and clear that same stable
reference afterwards. The fixed array cannot relocate during recursion;
cycle detection and expansion bounds are unchanged. Requalify without
suppressing the remaining diagnostic.

## Outstanding qualification

Prove scalar
compatibility, mixed-plan reload, uncertainty, redaction and denial controls,
and paired resource evidence. See the approved proposal for all applicable
requirements. No official publication or branch deletion is authorized.

The initial increment uses connector-only development; a local configured
worktree and reference formatter are unavailable. Require the exact
automatic development preflight before an ordinary PR, followed by all
applicable full qualification and independent distribution evidence.
