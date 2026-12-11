# ADR 0002 Initial functional scope

**Accepted design direction** · Implementation planned

## Decision

Select the System Provider as the first provider. The first usable engine release should return
basic operating system, CPU, physical memory, uptime, and hostname information. The runtime should
own two separate control operations, a temporary logging level change and graceful shutdown.

Start with a foreground daemon for the current OS user. Use built-in defaults with optional TOML,
human-readable CLI output with optional JSON, console logging, and on-demand reads. Add service
integration, additional instance scopes, persistent logging, and persistence incrementally as
concrete deployments need them.

## Rationale and consequences

Read-only system information gives the first invocation path a concrete provider contract.
Runtime controls exercise the lifecycle and authorization boundaries without coupling the daemon
to that provider. A usable foreground release gives the project a place to validate those choices
before it takes on service installation or persistent state.

The [runtime specification](../architecture/runtime.md#first-usable-release) defines the rollout.
The [capability catalog](../capabilities.md#planned-foundation-capabilities) lists planned behavior
and proposed identifiers. Follow [ADR 0001](0001-foundations.md) for the broader project scope.
