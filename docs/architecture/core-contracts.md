# Core contracts specification

**Accepted design requirements** · Implementation planned

[ADR 0003](../decisions/0003-core-contracts.md) records the decision and rationale. Concrete
types, identifiers, and boundary representations require detailed design.

## Capabilities and resources

- Use public textual capability identifiers. An implementation may use optimized identifiers
  internally when useful. Support fine-grained operations and aggregates where appropriate.
- Identify a resource by its native identifier in the context of its resource type and provider.
  A resource identity refers to an entity. An access address locates or routes access to it and
  may change independently. A capability takes a resource target only when its contract needs one.
- Let multiple providers implement a capability. Start with explicit provider selection whenever
  more than one implementation is applicable. Report known reasons for unavailability.
- Describe each contract's inputs, outputs, effects, permission requirements, privileges, risks,
  and availability. Version the contract independently of the engine when compatibility requires
  it. Document a permission declaration as a requirement and consult the actual grant when
  authorizing an operation. Check every effect of an aggregate under the
  [authorization policy](../security/architecture.md#authorization-and-discovery).
- Maintain the [capability catalog](../capabilities.md) as the documented inventory and status
  record. Use a runtime registry to discover capabilities offered by providers and the engine
  runtime in the current instance. Filter discovery as required by policy. Where disclosure is
  permitted, distinguish available contracts from unavailable contracts and report any known reason.
  Use the [Universal Capability Atlas](../vision/capability-atlas.md) to track prospective domains
  and integration opportunities.

The initial System Provider contract set is listed in the [capability catalog](../capabilities.md#planned-foundation-capabilities).
Collect metrics on demand initially. Add subscriptions and configurable sampling when workloads
justify them. Define sampling and resource limits when those contracts are designed.

## Data and types

- Start with native typed C++ contracts as the source of truth. Use a hybrid model by adding only
  the dynamic primitives and collections needed at a boundary. Introduce external schemas when
  consumers need them. Keep business contracts separate from serialization and transport.
- Use UTF-8 at public boundaries. Preserve numeric precision and check conversions for range and
  loss of precision. Each contract defines its canonical units. Presentation layers convert units
  for display.
- Use `std::chrono` types for time. Represent absolute instants in UTC and use suitable monotonic
  clocks for elapsed time and deadlines.
- Represent optional values explicitly and distinguish absent data from an error. Specify partial
  success per contract, including which results can be returned with failures and how callers
  identify them.
- Validate inputs strictly at trust boundaries and enforce business invariants inside components.
  Reject unknown parameters by default. Allow extensions only when the contract defines how to
  handle them. Document explicit defaults.
- Set bounded, configurable data limits. Introduce streams and references when large payloads
  justify them. Use established serialization libraries when justified by the boundary and its
  compatibility needs.

Exact System Provider data structures remain open. The [IPC profile](ipc.md#framing-representation-and-compatibility)
uses UTF-8 JSON initially. Library and wire type details remain open, including lossless
handling of 64-bit integers by JavaScript clients.

## Errors and diagnostics

- Use `Result<T>` as an alias for `std::expected<T, Error>`. Represent expected failures with
  `std::expected` and contain exceptions at appropriate boundaries. Distinguish recoverable
  failures from conditions that require termination. Distinguish a timeout from cancellation.
- Define stable error codes, optional messages, and useful context. Support general engine errors
  and extensible specialized domains. Preserve native error domains and codes and retain the
  original cause when adding context. Add context when it helps callers diagnose or act.
- Disable automatic retries by default. Any explicit retry policy must be bounded and stop retrying
  permanent failures. See [runtime recovery](runtime.md#supervision-and-recovery) for restarts.
- Filter public errors and protect internal diagnostic detail. Log at the boundary responsible for
  handling or reporting the failure, avoiding duplicate records. Emit structured diagnostic events
  and human-readable console output. Use English diagnostics initially and keep error codes
  language-independent. Add correlation identifiers when needed.
- Support `trace`, `debug`, `info`, `warning`, `error`, `critical`, and `off`. Default ordinary
  logging to `info`. Keep security audit events independent of ordinary thresholds, including
  `off`. Start with minimal logging infrastructure and adopt an established library when justified.

The exact `Error` representation, `Result<T>` contract details, public error codes, ownership,
allocation behavior, and diagnostic interfaces remain open. See the
[open design questions](overview.md#open-design-questions).
