# ADR 0011 First release and implementation strategy

**Accepted release scope and strategy** · Implementation planned · Round 11.3

Set Universal Engine v0.1.0 as the first functional milestone, targeting Windows x64 and Linux x64.
Qualify the current-user foreground engine, initial System Provider and controls, authenticated
local IPC and CLI, and portable binary distribution on both targets.

Approve detailed contracts before implementation. Integrate small vertical slices in the logical
order set out in the roadmap, adjusting the order to reviewed requirements and actual dependencies.
Require CI and explicit owner authorization before merging. Publish official releases only after
qualification and explicit owner approval.

This scope exercises the core, platform, security, and communication boundaries without requiring
future subsystems. The [v0.1.0 release specification](../releases/v0.1.0.md) defines scope and
readiness. The [roadmap](../../ROADMAP.md) defines implementation phases and the
[contribution guide](../../CONTRIBUTING.md#development-strategy) defines review and integration.
This refines [ADR 0002](0002-initial-functional-scope.md) and [ADR 0004](0004-runtime-and-supervision.md).
