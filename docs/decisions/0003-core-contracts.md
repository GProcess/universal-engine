# ADR 0003 Core contracts

**Accepted design direction** · Implementation planned

## Decision

Expose named, typed capabilities that can describe individual operations or aggregate related
effects. Give providers room to implement the same contract and begin with explicit selection.
Use a documented catalog for design and status and a runtime registry for discovery and dispatch.

Start with native C++ contracts and introduce dynamic representations only where a boundary
requires them. Keep serialization separate. Use `Result<T>` as an alias for
`std::expected<T, Error>` for expected failures and contain exceptions at appropriate boundaries.

## Rationale and consequences

Native types give the first provider and runtime controls concrete validation and error behavior.
Boundary representations can evolve without binding the core to a transport or a schema format.
Public textual identifiers and independent contract versions let clients and providers evolve at
different rates where needed.

The [core contracts specification](../architecture/core-contracts.md) defines the capability,
data, error, and diagnostic requirements. Review the [open design questions](../architecture/overview.md#open-design-questions)
before choosing concrete types, codes, ownership rules, or public representations. This decision
refines the portable core and error-handling direction in [ADR 0001](0001-foundations.md).
