# ADR 0004 Runtime and supervision

**Accepted design direction** · Implementation planned

## Decision

Define the engine lifecycle around explicit state transitions and ownership. Initialize components
in dependency order. Begin with synchronous typed native calls and add asynchronous boundaries
when a workload justifies them. Use bounded execution and idempotent graceful shutdown. Support
configurable provider activation and retain activated providers until shutdown initially.

Run the first daemon in the foreground without automatic restart. Prefer native operating system
supervision for managed engine deployments. The engine may supervise workloads it manages, with
one restart authority assigned to each process at a time.

## Rationale and consequences

Explicit ownership keeps startup and shutdown predictable. Deferring concurrency mechanisms
reduces the number of execution paths that the first provider must support. Reusing an existing
service manager avoids competing restart policies and gives deployments familiar controls.

The [runtime specification](../architecture/runtime.md) defines lifecycle, provider ownership,
execution limits, and recovery. The [open design questions](../architecture/overview.md#open-design-questions)
track concurrency, resource budgets, and packaging. This decision refines the modular runtime
direction in [ADR 0001](0001-foundations.md).
