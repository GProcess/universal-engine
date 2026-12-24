# Round 71 — Custom Extension Points

Task 075. The maintainer approved EXT-71-01–12 following
[Task 074 closure](https://github.com/GProcess/universal-engine/pull/71#issuecomment-8022744700)
and the [Round 71 proposal](https://github.com/GProcess/universal-engine/pull/71#issuecomment-8022497872).

Option B: optional typed extension-point definitions with independent
identity/version and a bounded scoped association catalog. Reuse
existing contribution metadata, comparison, resolution, binding and
invocation. Explicit host admission for mutation and consumption,
nonreused registration tokens, exact contract facets, independent
effect-time protection and stable borrowed definitions. No implicit
grant, mandatory registry, new ABI or automatic module lifecycle.

The initial synchronous native profile uses a small shared scope
identity and monotonic 64-bit registration serials; no identity is
reused in a live scope. The host supplies capacity limits and current
owner/provider trust and lifetime policy. The caller must keep
borrowed definitions and applicable module leases live. Typed
consumption holds a reentrancy guard through the operation, and
the native and protected adapters retain existing invocation checks.

See [Custom extension points](../../docs/custom-extension-points.md).
The current candidate requires full applicable remote qualification
and independent distribution audit; Round 72 is separate.
