# Core contracts specification

**Accepted design requirements** · Error and Result integrated through PR #4

[ADR 0003](../decisions/0003-core-contracts.md) records the decision and rationale. [DD005](registry.md) defines
typed in-process capabilities. Wire representations still require detailed design.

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

The [System Provider specification](system-provider.md) defines the first portable capability
contracts.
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

The [IPC profile](ipc.md#framing-representation-and-compatibility)
uses UTF-8 JSON initially. Library and wire type details remain open, including lossless
handling of 64-bit integers by JavaScript clients.

## Errors and diagnostics

### Portable C++ contract

`universal::Result<T>` in `<universal/result.hpp>` aliases `std::expected<T, Error>`. Expected
failures use the error branch. The value branch supports `Result<void>` for success without a
payload, move-only payloads, and an absent `std::optional` value as a successful result. A contract
that permits partial success represents it explicitly in its own payload. The alias supplies two
branches and leaves retry decisions to the caller's policy.

`universal::Error` in `<universal/error.hpp>` requires an explicit portable generic `ErrorCode`.
Compare errors by their relevant accessors. `error_code_name` returns the following stable,
language-independent names from static storage. Unknown values yield an empty view.
Numeric enum values are private. [DD004](runtime.md#lifecycle-and-ownership) adds
`invalid_state` to DD001 for invalid transitions and conflicting driver operations. DD005 appends
`not_found` and `ambiguous` for authorized resolution.

| Code name | Meaning |
| --- | --- |
| `invalid_argument` | A caller argument violates the operation contract. |
| `unsupported` | The implementation or platform does not provide the requested operation. |
| `unavailable` | A supported operation cannot currently use a required source or service. Retryability is unspecified. |
| `permission_denied` | Access was denied. |
| `timeout` | The applicable deadline was reached. |
| `cancelled` | Cancellation of the operation was confirmed. |
| `resource_exhausted` | A required resource was exhausted. |
| `internal_error` | A confirmed, recoverable failure occurred inside the engine. |
| `unclassified` | A confirmed failure has no sounder classification. Use only as a last resort. |
| `invalid_state` | The current state or an operation in progress precludes this call. |
| `not_found` | No binding matches the requested scope. |
| `ambiguous` | More than one declared binding matches. |

A minimal error has a code and may include `NativeError`. Native detail preserves its original
`win32` or `posix_errno` domain and all 32 raw bits, including unmapped values. Minimal construction
and moves between minimal errors are nonthrowing and allocation-free.

A specialized business identity may supplement the generic code when a concrete operation needs
one. Storage for that identity is deferred. Native domain and code preservation is independent of
any specialized business identity.

An error owns its optional message and one operation name closest to the failure. Each field
accepts a nonempty string only while absent. Empty input, an occupied field, or a recoverable
allocation or length failure causes the attachment to return `false` and leaves the error
unchanged. Copies own independent text and may allocate. If copy assignment fails, it propagates
the exception and leaves both the source and destination unchanged. Text accessors borrow views
from lvalue errors. Mutation, movement, assignment, or destruction can invalidate those views.
Synchronize shared access when mutating an instance.

### Adapter and runtime boundaries

When a native API indicates a relevant failure, the adapter must capture the native detail
immediately, before intervening work can overwrite it. Classify the failure in the context of the
operation. The raw number alone is insufficient to classify it. Later layers preserve the code,
native detail, and any existing context. The
[native System Provider](system-provider.md#native-errors) defines its operation mappings.

Translate recoverable exceptions at the responsible boundary. Resource exhaustion during an
operation may become `resource_exhausted` where recovery is safe. Diagnostic attachment failure
preserves the original error. An unexpected internal exception may become `internal_error` only
after confirming the failure and verifying integrity. Compromised integrity requires termination.

A failed exchange can leave the effect of a mutation unknown. Preserve that distinction in the
future [invocation contract](ipc.md#sessions-and-outcomes). A timeout alone proves neither
cancellation nor rollback. Disable automatic retries by default. Any future explicit retry policy
must be bounded and stop on permanent failures. See
[runtime recovery](runtime.md#supervision-and-recovery) for restarts.

### Disclosure and diagnostics

Treat `Error` as internal diagnostic data at a trust boundary. A future client receives only a
public code authorized for disclosure and supplies its own display text. A code name grants no
disclosure rights. Producers supply only approved, engine-authored UTF-8 messages and operation
names. Validate and bound external values before copying. Keep secrets, raw external input, and
verbatim exception text out of diagnostics. Restrict native domains, numbers, and system text to
authorized diagnostics on demand.

DD005 filters in-process results. Wire mapping, external diagnostics, logging and audit remain future
work. The portable types perform no automatic logging or public serialization and have no effect
on audit. The planned logging boundary records failures without duplication and supports structured
events and human-readable English console output. Begin with minimal logging infrastructure and
adopt an established library when justified. Add correlation identifiers when needed. The planned
levels are `trace`, `debug`, `info`, `warning`, `error`, `critical`, and `off`, with ordinary
logging defaulting to `info`. Keep security audit events independent of ordinary thresholds,
including `off`. See the [open design questions](overview.md#open-design-questions).
