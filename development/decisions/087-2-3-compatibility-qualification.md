# Task 087.2–087.3 — Compatibility policy and executable qualification

The maintainer explicitly approved ABI-087-01–03 after
[087.1 qualified closure](https://github.com/GProcess/universal-engine/pull/90#issuecomment-8046143536).
Base `85d83717ade34e9d7a8dbf34f8c071ca24ef06a3`, tree `c0661a6b0ff716c5aef6ecc4313abb95d11e5be2`.
See [binary and wire inventory](087-1-binary-wire-inventory.md) and
[approved M08 plan](m08-task-plan.md). Combine the policy and necessary
qualification controls into one candidate to avoid redundant
native matrix executions. The parent 087/G07 remain open until the
actual final candidate and integrated qualification pass.

## Approved policy

[ABI Compatibility and Negotiation](../../docs/abi-compatibility.md#v1-compatibility-and-evolution-policy)
records all three approved choices. Retain the four native C ABI
1.0 interfaces, independently versioned wire/schema grammar and
explicit compatible version selection. No new ABI or wire version,
implicit fallback, source/layout modification, cross-toolchain promise,
support duration, dependency or release. Preserve qualified native
platforms and explicit ownership/error/lifetime and effect semantics.
Existing code already implements the approved exact-version refusal;
no demonstrated product-code change is required.

## Executable qualification matrix

Retain existing independent SDK fixtures and actual tests rather
than duplicate their positive and refusal cases. Verify actual job
logs on the exact candidate (not solely the presence of a test name).

| Scope | Existing installed SDK execution / evidence |
| --- | --- |
| Base ABI and negotiation | NativeAbiConsumer and AbiNegotiationConsumer: actual shared C11 producer, known/unknown version preferences, null/undersized outputs, exact/larger capacity and canaries, malformed size/version/status and changed failure output. |
| Activation and contribution | NativeActivationConsumer, NativePublicationConsumer: separate query/initialization and partial cleanup, absent/malformed interfaces, exact scalar and protected effect bridge, failure/output checks and authority refusal. |
| Module generations and lifetime | NativeLifetimeConsumer and NativeReplacementConsumer: independent complete/legacy/malformed/failing fixtures, quiescence, lease limits and retained borrows, terminal deactivation/release, compatible/incompatible replacement and actual version/contract refusal. |
| External framing and interaction | BoundaryFrameConsumer and ExternalSessionConsumer: exact frame and payload identity, seeded malformed cases and bounded bytes, separate producer, version/sequence and effect failure controls. |
| Metadata and dependency schemas | ExtensionDiscoveryConsumer and ExtensionDependenciesConsumer: schemas 1/2, malformed syntax, unsupported schema, invalid versions/dependencies and size bounds. |
| Native read and local/remote interaction | ResourceControlConsumer, LocalInstanceConsumer, optional RemoteInstanceConsumer: exact scoped protocol, interruption/indeterminate outcomes, replay and malformed message refusal, native capability restrictions and remote TLS admission. |
| Custom native extension points | ExtensionLoadingConsumer, FramedConsumer, DeferredConsumer and RestrictiveConsumer: explicit selected versioned association, malformed frames, policy rejection, no implicit authority. |

Two evidence gaps are addressed in the existing private installed SDK
qualification module, without changing shipped headers/examples or
package membership: combined C11 and C++23 layout, signature, status
and constant assertions for all four interfaces, and actual toolchain
export inventory checks for independently built complete and legacy
lifetime fixtures. Complete must expose ten names; legacy exactly
seven, with all three lifetime entry points absent. Check the ELF
dynamic defined names or MSVC PE export table against the exact
expected set, rejecting missing or extra entries. No extra product
dependency; toolchain utilities used only in the disposable installed
consumer. Preserve the existing standalone header counts and all
consumer execution. The native pointer bridge size/alignment is
explicitly checked on 64-bit targets; no 32-bit or universal ABI claim.

The approved existing full PR matrix is required because the private
qualification input and canonical technical document change. Preserve
all five workflows and original five outer/eleven inner archive audits;
require actual new layout/export checks and independent positive/
refusal execution on the relevant native platform/toolchain. An
exact-tree post-integration reuse assessment may retain applicable
proof only if the active policy explicitly accepts the changes;
otherwise perform the full applicable main qualification. No duplicate
optional tests, analyzer policy relaxation or performance investigation.
Record exact candidate/main receipts and any platform/tool limits
before 087.2, 087.3, Task 087 and G07 close. Next authorized task
after closure: 088.1 distribution inventory; no release or protection
change.
