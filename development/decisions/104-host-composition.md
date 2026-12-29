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

## Outstanding work

Implement strict schema 2 request and plan parsing, exact schema 3 opt-in
and output, passive mixed-profile discovery and typed plan preflight.
Bind all required routes and adapters explicitly; stage and retain admitted
sessions, preserve live authority, one deadline and cancellation, and
validate results before publishing after reverse cleanup. Prove scalar
compatibility, mixed-plan reload, uncertainty, redaction and denial controls,
and paired resource evidence. See the approved proposal for all applicable
requirements. No official publication or branch deletion is authorized.

The initial increment uses connector-only development; a local configured
worktree and reference formatter are unavailable. Require the exact
automatic development preflight before an ordinary PR, followed by all
applicable full qualification and independent distribution evidence.
