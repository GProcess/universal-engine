# Round 70 — Reusable Recursive Composition

Task 074. The maintainer approved REC-70-01–12 on 2026-12-24 following
[Task 073 closure](https://github.com/GProcess/universal-engine/pull/70#issuecomment-8020889780)
and the [Round 70 proposal](https://github.com/GProcess/universal-engine/pull/70#issuecomment-8020718471).

The complete approved decision is the linked proposal. Use a distinct
optional composed endpoint, existing versioned contribution metadata
and exact explicit bindings. Validate finite hierarchical dependencies,
all branches, aggregate checked budgets, effect coverage, independent
admission and mandatory properties. Preserve scoped authority, one
deadline and stop token, nested owner lifetimes and structured failure
paths. No implicit grant inheritance, captured-authority fallback,
unbounded recursion, arbitrary callback recursion, retry, rollback,
mandatory runtime or ABI change.

## Implementation boundary

The first internal increment adds call-scoped execution to existing
sequence/control building blocks. The existing execution entry points
retain their behavior. The scoped entry points accept an explicit
scope per sequence node, including an empty scope for native nodes.
Control scopes distinguish predicate, first and second child, including
the unselected child. Scope shape is checked before admission; effect
enforcement and revocation remain at the protected invocation boundary.
The reusable endpoint must call only the scoped entry points.

The candidate implements the optional composed endpoint with exact
contract facets, explicit stable child associations and caller-provided
scope entries. Preflight validates all reachable occurrences without
callbacks. Native stack depth is additionally capped at 64; the caller
may impose any smaller depth. Aggregate limits charge all potential
control alternatives conservatively. Per-call composed admission sees
the exact binding and endpoint. Reverse execution-order release retains
nested move-only results without transferring payload ownership.

See [Recursive Composition](../../docs/recursive-composition.md).
Native and independent SDK controls, protected invocation controls,
paired benchmarks and distribution qualification are included in
[PR 71](https://github.com/GProcess/universal-engine/pull/71).
Qualification remains pending. Round 71 is a separate decision.
