# ABI Compatibility and Negotiation

Task 052, M05. The optional C++23 header `ue/abi/Compatibility.hpp`
adapts the unchanged [C ABI foundation](native-c-abi.md).
It does not load modules, establish trust or grant authority.

## Public C++ negotiation reference

Include `ue/abi/Compatibility.hpp`. All declarations below are in
ue::abi; the underlying C descriptor and callback types are declared
in ue/abi/Extension.h. These are native C++ declarations, not exported
C ABI structures.

| Declaration | Members or exact call shape |
| --- | --- |
| SAbiVersion | Major and Minor are uint32_t; defaulted constexpr noexcept equality compares both. |
| AbiV1 | Inline constexpr SAbiVersion with the base ABI major and minor constants. |
| SAbiFailure | Phase, Reason, optional Requested version, optional raw Status and uint32_t Attempts. |
| SAbiNegotiation | Owned ue_abi_extension_descriptor Descriptor and uint32_t Attempts. |
| AbiNegotiationResult | std::expected<SAbiNegotiation, SAbiFailure>. |
| IsKnownAbiVersion | SAbiVersion by value; constexpr noexcept bool, true only for AbiV1. |
| ValidateAbiDescriptor | SAbiVersion requested, uint32_t capacity, const ue_abi_extension_descriptor&; constexpr noexcept std::expected<void, EAbiFailureReason>. |
| NegotiateAbi | ue_abi_extension_query_fn and std::span<const SAbiVersion>; noexcept AbiNegotiationResult. |

The three functions and equality comparison are nodiscard. No
negotiation operation retains the preference span, entry point or
descriptor reference. The caller establishes the live, readable
objects and trusted native code lifetime; capacity is a byte count,
not a pointer-validation mechanism.

| EAbiFailurePhase | Applicable EAbiFailureReason values |
| --- | --- |
| Selection | MissingQuery, NoKnownVersion |
| Query | IncompatibleVersion, ProducerFailure, UnknownStatus |
| Validation | ModifiedFailureOutput, InsufficientCapacity, InvalidSize, VersionMismatch |

Direct descriptor validation may additionally return NoKnownVersion.
NegotiateAbi checks a null query before preferences; a selection
failure has no Requested or Status and zero Attempts. Once a producer
has been called, failures preserve the requested version and raw
status, even zero when the returned success descriptor is malformed.
A successful negotiation reports one attempt. The current negotiation
always supplies the known descriptor capacity, so InsufficientCapacity
is a direct-validation refusal rather than an expected negotiation
failure with the current profile. These aggregates do not encode a
portable binary layout or guarantee producer trust.

## Selection and validation

The caller supplies an ordered, borrowed span of acceptable versions
and an already approved, live `ue_abi_extension_query_fn`.
Only ABI 1.0 has an implemented representation contract. Unknown
preferences are skipped, duplicate known preferences are not retried,
and an empty or wholly unknown sequence is refused without calling
the producer. A null query is rejected before selection. At most one
producer call is possible with the current set of known contracts.
No future version, automatic minor-version compatibility or conversion
is inferred. When additional contracts are implemented, only an explicit
compatibility refusal may permit a different known preference.

```mermaid
flowchart TD
    Start["Trusted query and ordered preferences"] --> Select["Select known contract"]
    Select -->|None| Refuse["Selection failure"]
    Select -->|ABI 1.0| Call["Synchronous query into local 12-byte descriptor"]
    Call -->|Nonzero status| Failure["Verify unchanged output and classify status"]
    Call -->|Zero status| Validate["Validate capacity, size and version"]
    Validate -->|Valid| Success["Return descriptor by value"]
    Validate -->|Invalid| Invalid["Validation failure"]
```

`ValidateAbiDescriptor` accepts a live readable descriptor and the
established available capacity. It first rejects an unknown contract
or capacity below 12, then requires the exact ABI 1.0 size and matching
major/minor. A larger available capacity does not authorize reading
an unknown tail. `NegotiateAbi` always supplies exactly 12 bytes in a
zero-initialized local object. It checks all three fields for observable
changes on nonzero status. A producer which changes and restores the
same values cannot be detected by this check.

## Results and ownership

The result is `std::expected<SAbiNegotiation, SAbiFailure>`, not a C
ABI representation. Success owns a descriptor value and attempt count.
Failure identifies selection, query or validation, the reason, requested
version and raw status when present, and the number of calls (0 or 1).
A nonzero status other than the documented values is unknown failure.
A changed failure output is a validation failure even if its status
was a compatibility refusal. A malformed successful output is never
published. No implicit retry of producer or validation errors occurs.

The preference span and entry point are borrowed only during the call.
The caller ensures the entry point remains executable and the sequence
is live and unmodified. No pointer is retained, no dynamic allocation
is required and no global registry or worker is introduced. This is
not an arbitrary pointer validator or a sandbox: trusted code may
misbehave outside the ABI contract. A native crash or a C++ exception
escaping the noexcept boundary is not recoverable by this adapter.

## V1 compatibility and evolution policy

Task 087 applies approved ABI-087-01–03 to the four independently
versioned native C ABI 1.0 contracts and existing portable formats.
The V1 compatibility commitment is effective upon the qualified
1.0.0 release, not retroactive to arbitrary pre-1.0 builds.

| Boundary | Compatibility commitment |
| --- | --- |
| Public C++23 source | Supported source contracts in [SDK Integration](sdk-integration.md#v1-public-source-contract); rebuild against a selected compatible SDK. No universal cross-toolchain C++ ABI. |
| Native C ABI | Base query, activation, contribution and lifetime version 1.0 separately. Compatible target ABI, natural alignment, architecture, calling convention, runtime and loader environment required. Initial supported envelope: Windows x64 MSVC and Linux x64 GCC/Clang, as independently qualified. No blanket mixed-toolchain or cross-OS binary promise. |
| Wire and schema | Explicit implemented versions and grammar of each profile; serialize fields, not native object layouts. Unknown or malformed formats are refused. Structural validity, trust, admission and authority remain distinct. |

Preserve the published C header paths, ten entry-point names, function
pointer types, status values, fixed structure layouts and existing
ownership rules. The optional activation, contribution and lifetime
interfaces require explicit negotiation and admission; support for
one interface does not establish support for another. Producer memory
is released by the producer; caller-owned outputs and synchronous
borrowed callbacks do not transfer allocation or lifetime. Failed
cleanup/release and indeterminate effects retain their terminal
semantics. ABI validation is not confinement or pointer validation.

The supported wire and schema versions are the current UEBF 1.0
framing, reserved 1.0.0 representations, external interaction and
resource read 1.0.0, local publication 1.0, local/remote session
1.0.0, extension-provided framed interaction 1.0.0, and extension
declaration schemas 1 and 2. See the mechanism specifications:
[boundary representation](boundary-representation.md),
[external sessions](external-session.md),
[resource control](resource-control.md),
[local interaction](local-multi-instance.md),
[remote interaction](remote-distributed-interaction.md),
[extension interaction](extension-provided-interaction.md),
[extension discovery](extension-discovery.md) and
[dependencies](extension-dependencies.md).
Native profile versions and semantic associations remain separate
from wire identities. Optional features are not experimental merely
because of platform or dependency requirements.

### Negotiation, refusal and changes

Only explicitly implemented versions may be selected. A future
additive contract requires a separately specified compatible prefix,
validated capacity and size, field and semantic rules, and positive
and refusal tests. An incompatible ABI or wire layout needs a new
explicitly versioned contract. Neither a larger buffer nor a newer
minor version implies compatibility. Select another known contract
only following an explicit compatibility refusal and the applicable
selection policy; never treat malformed output or an internal error
as a fallback request. No implicit translation, trust downgrade,
automatic retry after possibly executed effects, or unsafe legacy
fallback. No additional version is implemented by this policy.

Product SemVer and contract versions have distinct purposes. After
1.0.0, incompatible changes to declared public source, binary or
wire commitments require a major product release; compatible additions
require a minor release and compatible fixes a patch release.
A major product version change does not by itself establish an
ABI or wire version change; each contract retains its own identity.
Keep supported old contract paths functional during a compatible
transition and independently verify each supported old/new path.
Document deprecation, the supported replacement and concrete
migration instructions before removal in a major release. Provide
explicit version selection rather than silently reinterpret old
data or an unknown layout. No fixed support period or indefinite
support guarantee for every historical format is made.
Security corrections fail closed and disclose relevant compatibility
impact; do not keep an unsafe fallback to preserve apparent
compatibility.

### Versioned protocol reference map

Select the exact contract before decoding or admitting an operation.
The framing version, semantic version, representation version,
declaration schema and product version are separate selections.

| Profile | Implemented identity/version | Structural limit or encoding | Detailed reference |
| --- | --- | --- | --- |
| Boundary framing | UEBF 1.0 | 12-byte header, 28-byte fixed body metadata; big-endian, 34 bytes to 16 MiB configured body | [Framing](boundary-representation.md#wire-profile-10) |
| Reserved representations | ue.boundary.bytes, ue.boundary.utf8, ue.boundary.uint64_be, each 1.0.0 | Raw bytes, Unicode scalar encoding, or exactly eight big-endian bytes respectively | [Ownership and validation](boundary-representation.md#ownership-and-validation) |
| Trusted child interaction | ue.process.interaction 1.0.0 | 32 KiB frame body, nine-byte message envelope, 409-byte descriptions, at most 64 contributions | [Message kinds and layouts](external-session.md#protocol-100) |
| Mediated file read | ue.resource.read_request and ue.resource.read_reply 1.0.0 | 24-byte echoed identity, 28-byte request payload, at most 4096 reply data bytes | [Read protocol and quotas](resource-control.md) |
| Local publication | UEIP 1.0 | Exactly 80 bytes, big-endian version and process fields | [Local instance](local-multi-instance.md) |
| Local authenticated session | ue.instance.local 1.0.0 | 1024-byte frame body, at most 64 requests, maximum 60-second deadline | [Authentication and interaction](local-multi-instance.md) |
| Remote authenticated session | ue.instance.remote 1.0.0 | TLS 1.3, explicit trust anchor and certificate pin; 1024-byte frame body, at most 64 requests, maximum 60-second deadline | [Remote trust and session](remote-distributed-interaction.md) |
| Selected framed interaction | ue.interaction.framed 1.0.0 | 14-byte illustrative frame header, little-endian correlation and length, at most 65536 payload bytes | [Selected interaction](extension-provided-interaction.md) |
| Extension metadata | Schemas 1 and 2 | Canonical LF-delimited text, 1024 or 8192 bytes respectively; schema 2 up to 16 dependency declarations | [Schema 1](extension-discovery.md), [schema 2](extension-dependencies.md) |

The independent process wire format and the selected in-process
interaction frame are different contracts: never mix their endianness,
message kinds or length limits. The table gives structural maxima,
not permission, resource admission or proof of peer execution.
Native isolation and mediated resource profiles are separately
selected native contracts, not alternate encodings of these formats.

### Consumer migration and deprecation workflow

| Existing consumer situation | Action |
| --- | --- |
| Earlier flat SDK documentation paths | Update paths using the [distribution layout migration](distribution-compatibility.md#documentation-layout). |
| Changing the product or toolchain version | Select an exact compatible SDK and rebuild the consumer. Use separate prefixes for incompatible configurations; verify CMake package selection and the linked numeric product version. |
| Producer or consumer changes a C ABI interface | Negotiate the exact implemented interface version and retain its documented capacity, alignment, calling convention and ownership requirements. Reject unknown versions or malformed successful descriptors. |
| Wire or declaration schema changes | Select an explicitly implemented version and retain that version's identity and grammar. Do not reinterpret old bytes under a new contract; migrate only through an explicitly specified conversion. |
| A public API is deprecated | Record the affected declaration and version, supported replacement, migration steps, compatibility impact and qualification evidence. Keep the supported old path during a compatible transition; removal requires the applicable approved major release. |
| A security correction changes behavior | Refuse unsafe inputs and environments. Document the compatibility impact and qualify the affected positive and refusal paths; no unsafe legacy fallback. |

The migration procedure does not announce a new deprecation, removal,
support period or version transition. It describes the existing approved
compatibility policy and how a consumer should apply it.

### Qualification boundary

Use actual independent C11 producers and C++23 consumers, including
the installed/relocated and extracted SDK, in the supported native
environments. Check sizes, alignment, offsets, calling convention
and function pointer types, actual module exports, bounded resource
and lifetime semantics, supported inputs and incompatible/malformed
refusals. Existing positive and negative controls are retained;
new compatibility claims require matching executable evidence.
Do not infer binary compatibility from identical headers, source
versions, compiler names or a shared language standard.

## C ABI entry-point reference

All four installed C headers can be used from C11 or C++23. Each
interface independently implements ABI 1.0; the product release
number is not an ABI selector. The C++ declarations use C linkage
and noexcept, with UE_ABI_CALL for the platform calling convention.
On qualified Windows x64, the calling convention is cdecl. Use the
declared UE_ABI_API import/export configuration for the appropriate
producer or consumer. Do not define both import and export macros.

| Interface | Header | Descriptor and other fixed-size data |
| --- | --- | --- |
| Base query | `ue/abi/Extension.h` | `ue_abi_extension_descriptor`: 12 bytes, alignment 4 |
| Activation | `ue/abi/Activation.h` | `ue_activation_descriptor`: 12 bytes, alignment 4 |
| Contribution | `ue/abi/Contribution.h` | `ue_contribution_query_result`: 16 bytes; `ue_contribution_description`: 416 bytes; scalar: 8 bytes |
| Lifetime | `ue/abi/Lifetime.h` | `ue_lifetime_descriptor`: 16 bytes |

These sizes apply to the qualified native ABI, not a portable wire
encoding. Use the declared structure types, exact version constants
and capacity constants rather than hard-coding layout or casting
arbitrary bytes. Natural alignment is required. The contribution
effect bridge contains native pointers, not serializable data.

### Canonical producer exports

Each returns `ue_abi_status`. The typedef in the same row defines the
function-pointer signature; consult the installed header for exact
parameter types and calling convention. The final column links to
the full contract, including admission, validation and failure rules.
This table is an index, not permission to call a module directly.

| Export | Function pointer type | Interface | Call-specific obligation | Detailed contract |
| --- | --- | --- | --- | --- |
| `ue_extension_query` | `ue_abi_extension_query_fn` | Base | Requested major/minor, capacity and descriptor. On failure preserve valid output; no allocation or retained pointer. | [Specification](native-c-abi.md) |
| `ue_extension_activation_query` | `ue_activation_query_fn` | Activation | Separate exact version and descriptor; must not create an instance or retain output. | [Specification](extension-activation.md) |
| `ue_extension_activation_initialize` | `ue_activation_initialize_fn` | Activation | Host-owned output initially null; successful instance must be non-null. Producer allocates state and returns any partial state on failure. | [Specification](extension-activation.md) |
| `ue_extension_activation_cleanup` | `ue_activation_cleanup_fn` | Activation | Exactly once after failed initialization, including null state; never for successfully activated instance. No retry on failure. | [Specification](extension-activation.md) |
| `ue_extension_contribution_query` | `ue_contribution_query_fn` | Contribution | Exact active instance, requested version, capacity and query result. No publication or invocation; valid failed output unchanged. | [Specification](extension-publication.md) |
| `ue_extension_contribution_describe` | `ue_contribution_describe_fn` | Contribution | Exact active instance and validated index; caller-owned description unchanged on failure. | [Specification](extension-publication.md) |
| `ue_extension_contribution_invoke` | `ue_contribution_invoke_fn` | Contribution | Exact active instance and index, scalar input, capacity, output and written count initially zero. Success reports eight bytes. Failure leaves output and written unchanged. Scoped bridge only. | [Specification](extension-publication.md) |
| `ue_extension_lifetime_query` | `ue_lifetime_query_fn` | Lifetime | Exact quiescing instance, version and capacity. Unknown flags invalid; valid failed output unchanged. | [Specification](extension-lifetime.md) |
| `ue_extension_lifetime_deactivate` | `ue_lifetime_deactivate_fn` | Lifetime | Synchronously stop and drain instance activity and unregister producer callbacks. Success does not free the instance. | [Specification](extension-lifetime.md) |
| `ue_extension_lifetime_release` | `ue_lifetime_release_fn` | Lifetime | Only after successful deactivation; producer allocator releases instance. Success invalidates instance; failure terminal, no retry. | [Specification](extension-lifetime.md) |

### Contribution effect callback

`ue_contribution_effect_fn` is the synchronous, host-supplied callback
inside `ue_contribution_effect_bridge`, not an eleventh producer export.
It receives the borrowed context, effect ordinal zero, a uint64_t
request, capacity and a caller-owned uint64_t response. A failed
callback preserves valid response storage. The bridge is null for
`UE_CONTRIBUTION_SCALAR` and invocation-scoped for
`UE_CONTRIBUTION_PROTECTED_SCALAR`. The host checks the exact protected
effect, current authority and mapping; the producer receives no grant
or raw host resource. Never retain the context, callback or output
pointer, invoke asynchronously, or throw across the ABI.
See [publication and invocation](extension-publication.md).

### Shared status, bounds and lifetime rules

- The status type is uint32_t. UE_ABI_OK is zero. The known failures
  are INVALID_ARGUMENT (1), INCOMPATIBLE_VERSION (2),
  INSUFFICIENT_CAPACITY (3), RESOURCE_EXHAUSTED (4) and INTERNAL_ERROR
  (5), using the UE_ABI_ prefix. An unknown nonzero value is failure.
  Preserve raw failure status in host diagnostics when the adapter
  exposes it. A successful status still requires validation of output.
- The contribution query admits 1 through UE_CONTRIBUTION_MAX_COUNT
  (64) descriptions. Its three identifier arrays each have
  UE_CONTRIBUTION_ID_CAPACITY (128) bytes; require a canonical ID,
  NUL and zero padding. Only the two declared scalar profiles are
  supported. The lifetime flags permit only
  UE_LIFETIME_MODULE_RELEASE_ELIGIBLE; eligibility alone is not
  permission to release an OS loader reference.
- Caller-owned output buffers must be live, writable, naturally aligned
  and cover the accurately stated capacities. Failed query/description
  outputs are unchanged; invocation outputs and written count are
  unchanged on failure. Initialization is the explicit partial-state
  exception, with one cleanup attempt. Do not interpret invalid
  pointers or overlapping incompatible objects as supported inputs.
- Producer instance allocation and release remain paired within the
  producer. No caller frees opaque producer state. Keep module,
  instance, callback context and borrowed host definitions alive for
  every applicable call. Respect the host adapter's synchronization,
  admission and quiescence rules, including leases and external
  synchronization; the C ABI itself supplies no general race freedom.
- Structural validation, native provenance, trust and operational
  authority are independent checks. Loading or resolving a symbol
  may itself execute native code. These are trusted native contracts,
  not a sandbox. Cleanup, deactivation, release and OS-reference
  results do not prove rollback, absence of external effects or
  physical module unmapping. Follow the documented terminal-failure
  rules rather than replaying native operations.

## Qualification

The installed example separately compiles the existing C producer and
a C++ negotiation consumer. Native tests exercise the real producer,
empty and unknown preferences, duplicate preferences, null queries,
known/unknown statuses, each modified field on failure, malformed sizes
and versions, and all capacities below 12. Static checks verify
constexpr layout validation and noexcept. Tests do not simulate
additional supported ABI versions. Separate timing and allocation
executables compare successful, incompatible and malformed responses
with manual equivalent validation, using identical preferences and
producer operations, seven timing samples, no timing threshold and a
positive C++ allocation control. Allocation tracking does not intercept
every native allocator. No dynamic loading cost or confinement claim.
