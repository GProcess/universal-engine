# ABI Compatibility and Negotiation

Task 052, M05. The optional C++23 header `ue/abi/Compatibility.hpp`
adapts the unchanged [C ABI foundation](native-c-abi.md).
It does not load modules, establish trust or grant authority.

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
