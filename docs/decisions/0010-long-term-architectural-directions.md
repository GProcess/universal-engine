# ADR 0010 Long-term architectural directions

**Accepted long-term direction** · Rounds 08, 11.1, and 11.2

Keep separate design tracks for future subsystems while preserving common contracts. Explore a
general-purpose language with textual and visual representations, separate execution tooling,
and access through the public engine interfaces. Keep language tooling and future emulation
independent of the minimal engine.

Evolve orchestration, data, observability, AI assistance, and the ecosystem as concrete needs
emerge. Require explicit consistency, failure, security, and safety semantics at subsystem
boundaries. Track prospective integration domains in the Universal Capability Atlas.

Separate design tracks keep long-term investigation compatible with delivering useful increments.
See [subsystem directions](../vision/subsystems.md) and the [Capability Atlas](../vision/capability-atlas.md).
[ADR 0011](0011-first-release-and-implementation-strategy.md) sets the first release boundary.
