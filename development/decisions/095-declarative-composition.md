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
