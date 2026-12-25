# Trusted external process integration

Task 063. Optional C++23 host adapter `ue/process/ExternalSession.hpp`
and portable interaction codec `ue/process/ExternalProtocol.hpp`.
The mandatory core, native C ABI, M03 contracts and Task 062 frame
format are unchanged. Only the already qualified trusted direct-child
Windows and glibc Linux profiles are supported. The host must preserve
the [external process](external-process.md) and
[local transport](boundary-representation.md) trust assumptions.

## Protocol 1.0.0

Each complete Task 062 wire profile 1.0 frame uses semantic identity
`ue.process.interaction` version 1.0.0 and representation
`ue.boundary.bytes` version 1.0.0. No native object representation or
implicit conversion is transmitted. The frame body limit is 32 KiB.
The payload starts with one unsigned byte message kind and an eight-byte
unsigned big-endian request identity; the remainder is as follows.

| Kind | Direction | Request | Remaining payload |
| --- | --- | --- | --- |
| 1 Hello | Host to child | 0 | Empty |
| 2 Catalog | Child to host | 0 | Two-byte count, then exactly count descriptions |
| 3 Invoke | Host to child | Nonzero | Two-byte zero-based catalog ordinal, eight-byte unsigned input |
| 4 Effect | Child to host | Same invocation | Eight-byte unsigned request |
| 5 EffectReply | Host to child | Same invocation | Eight-byte unsigned response |
| 6 Result | Child to host | Same invocation | Eight-byte unsigned output |
| 7 Failure | Child to host | Same invocation | Eight-byte code: 1 invalid input, 2 resource exhausted, 3 execution failed |

Catalog count is 1 through 64. Each description is exactly 409 bytes:
one-byte profile (1 scalar, 2 protected scalar), contribution version
and contract version (three four-byte unsigned components each), followed
by contribution identity, contribution kind and contract identity.
Each identity field is 128 bytes, canonical qualified text followed
by at least one zero byte and only zero padding. Ordinal is its position
in the catalog, not an authority or a portable native handle. All
numeric fields are big-endian with no padding. Unsupported versions,
unknown messages and statuses, incorrect lengths, malformed identities
and mismatched directions or request identities are refused. Only
this exact protocol version is supported initially.

The selected profile associates its portable scalar with a stable
host-owned canonical contract and native uint64_t representations,
not with a producer-supplied native type or validator. The explicit
contract identity and version must match exactly one host definition.
Only one required input named input and one required output named
output, with complete effect and authority declarations, are supported.
Profile 1 declares neither effects nor authority requirements; profile 2
declares one effect and one or more authority requirements. Profile 2
may send at most one Effect per invocation. A success does not prove
that any effect occurred. Additional profiles require explicit future
versioned contracts; no arbitrary serialization is implied.

## Ownership and admission

```mermaid
flowchart TD
    P["Prepared trusted process"] --> L["Authorized exact endpoint transfer"]
    L --> N["Hello and bounded catalog"]
    N --> V["Validate and stage M03 definitions"]
    V -->|Complete| A["Owned active session"]
    V -->|Failure| F["No publication; explicit cleanup"]
    A --> B["M03 binding and invocation admission"]
    B --> I["Correlated request"]
    I --> E["Optional M03-mediated effect"]
    E --> I
    I --> R["Validated terminal reply"]
    I -->|Broken or uncertain| X["Invalidate channel and availability"]
    X --> C["Explicit observation and cleanup"]
```

Open consumes a prepared process and host-selected origin. Task 061
launch and abandonment policies and exact endpoint transfer remain
required. SSessionPolicy supplies a current trusted host decision for
the exact process, origin and selected contribution: before negotiation,
before publication, before dispatch and before any requested protected
effect. A true callback is not independent proof of trust, environment
integrity or authorization. Context is borrowed only for the synchronous
operation; callbacks must not retain native references or mutate the
owner. No session escapes before validation and registration of the
complete catalog. Failure after native launch reports that native code
may have run and preserves any cleanup error; preauthorized abandonment
cleanup can block. No untrusted execution is permitted.

The immovable session owns its process, channel, descriptors and scoped
M03 catalog. Host canonical definitions and effect mappings remain
borrowed and must outlive the session and applicable invocations.
Observation and enumeration require external synchronization with
mutation; concurrent or reentrant invocation, exit wait and Close
are refused. Enumeration spans are invalidated by availability changes.
Previously copied bindings retain stable descriptor associations until
owner destruction but are not operational after invalidation. Discovery
and resolution use the existing M03 mechanisms; publication grants no
authority. No background worker, global registry or queue is required.

## Invocation and interruption

Invoke and InvokeProtected validate exact descriptor/contract association
and supported profile. M03 performs admission, property assessment,
argument/condition validation and output validation. The adapter checks
current session authority before wire dispatch; protected calls also
use the exact M03 effect mapping, preflight and effect-time authority.
Only the host-selected typed scalar operation is exposed, not a grant,
pointer or target. A refused effect or effect execution error invalidates
the session; no subsequent success can hide it.

One invocation is active per session. IDs increase from one and are
never reused; exhaustion refuses further dispatch. No unsolicited
message is accepted where a different message is expected. On terminal
reply the matching request completes; a queued stale or invalid message
is refused when next consumed. These sequencing checks are not peer
authentication or proof that a compromised trusted peer waited for a
particular request.

The result distinguishes NotDispatched (confirmed zero wire progress or
refusal before dispatch), ConfirmedFailure (valid correlated failure),
ConfirmedSuccess (valid correlated success but host output construction
or validation may fail), and Indeterminate (possible dispatch without
a valid terminal receipt). The returned success contains only validated
M03 outputs. An M03 phase alone does not establish wire dispatch. A
failure receipt is not a rollback guarantee. Partial or unknown transfer,
EOF, malformed reply, wrong identity, duplicate effect, or interruption
after dispatch invalidates the session and withdraws operational
availability. No retry, resynchronization or automatic rollback is
attempted. The caller retains the owner for observation and cleanup.

Monotonic optional deadlines and stop tokens are checked before dispatch,
at effect admission and in native transfers. A ready native completion
can win a race with expiry; a host callback already in progress is not
forcibly interrupted. An effect that occurred before cancellation remains
an effect. Native launch and cleanup are synchronous and not subject to
a hard deadline. WaitExit and ObserveExit return confirmed native exit
receipts; an expired wait does not stop the child. Confirmation withdraws
availability without releasing the native identity. Close invalidates
the channel, attempts preauthorized abandonment cleanup, and releases
only after successful cleanup. Explicit Close retains ownership on
failure and is preferred to destruction, which cannot report errors.
Disconnection is not confirmation of exit or absence of effects.

## Qualification

The independent executable producer uses native platform transfers and
a separately implemented fixed wire profile without UE headers or linkage.
The consumer checks the independent golden hello, malformed messages,
bounded counts, duplicate and incompatible catalog entries, exact M03
association, no dispatch on authority/input refusal, scalar and protected
invocations, remote failure, host-invalid output, concurrency refusal,
truncation, wrong request, disconnect, deadline expiry, effect refusal,
cancellation after an effect, duplicate effect, and confirmed exit/release.
A repeated natural-exit/cleanup race test distinguishes channel EOF,
pidfd readiness, and collection of an actual native exit receipt.
Installed SDK execution and complete pre/post qualification are required.
Separate release timing and allocation programs compare the general session
adapter with a specialized direct composition for the exact independent
two-entry fixture. Both launch the same producer, authorize negotiation,
validate the catalog, use the same local framing and interaction codec,
perform M03 admission and output validation, and mediate the protected
effect with M03 authority. The fixed reference does not implement the
generic session's full dynamic validation, failure and lifecycle handling.
Seven alternating samples measure open (excluding preparation and cleanup)
and batches of 64 scalar and 64 protected invocations, excluding binding
and authority fixture construction. Output values and effect counts are
checked on both paths. Allocation tracking observes host C++ allocation
calls, not kernel or independent producer allocations; open retains
owned state and therefore releases are counted separately from cleanup.
Failure injection exercises every observed host allocation in successful
open, scalar and protected invocation paths, with no published partial
session, no dispatch on pre-dispatch failure and no hidden or repeated
protected effects. The task PR records exact candidate qualification
evidence and limitations.

## Installed public declaration reference

The wire profile uses bounded exact message and description encodings; decode
views borrow supplied storage, and callers provide the required scratch/output
storage. Structural decoding is not authentication or permission.
ExternalSession owns the child and channel, publishes only selected supported
contracts, and admits each invocation under fresh session and local contract
policy. Protected effects remain host-side with explicit grants. Failure
distinguishes remote outcome and local invocation errors; uncertain transfer or
protocol failure invalidates the session rather than authorizing replay. Close,
exit observation and wait are separate from business success.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### ExternalProtocol.hpp

Include `ue/process/ExternalProtocol.hpp`; namespace `ue::process::interaction`.

- `inline constexpr std::string_view ProtocolIdentity = "ue.process.interaction";`
- `inline constexpr SVersion ProtocolVersion{1, 0, 0};`
- `inline constexpr std::size_t BodyLimit = 32 * 1024;`
- `inline constexpr std::size_t EnvelopeSize = 9;`
- `inline constexpr std::size_t IdentityFieldSize = 128;`
- `inline constexpr std::size_t DescriptionSize = 25 + 3 * IdentityFieldSize;`
- `inline constexpr std::size_t MaxContributions = 64;`
- `inline constexpr std::size_t ScalarFrameCapacity = 128;`
- `enum class EMessage : std::uint8_t { Hello = 1, Catalog = 2, Invoke = 3, Effect = 4, EffectReply = 5, Result = 6, Failure = 7 };`
- `enum class EProfile : std::uint8_t { Scalar = 1, ProtectedScalar = 2 };`
- `enum class ERemoteFailure : std::uint64_t { InvalidInput = 1, ResourceExhausted = 2, ExecutionFailed = 3 };`

**struct SMessageView**

- `EMessage Kind;`
- `std::uint64_t Request;`
- `std::span<const std::byte> Payload;`

**struct SDescriptionView**

- `EProfile Profile;`
- `SVersion Version;`
- `SVersion ContractVersion;`
- `std::string_view Identity;`
- `std::string_view Kind;`
- `std::string_view Contract;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline TResult<std::size_t> CatalogCount(std::span<const std::byte> payload) noexcept;`
- `[[nodiscard]] inline TResult<SDescriptionView> DecodeDescription(std::span<const std::byte> bytes) noexcept;`
- `[[nodiscard]] inline TResult<void> EncodeDescription(const SDescriptionView& view, std::span<std::byte> output) noexcept;`
- `[[nodiscard]] inline TResult<void> ValidateMessage(const SMessageView& message) noexcept;`
- `[[nodiscard]] inline TResult<std::size_t> EncodeMessage(const SMessageView& message, std::span<std::byte> scratch, std::span<std::byte> output) noexcept;`
- `[[nodiscard]] inline TResult<SMessageView> DecodeMessage(std::span<const std::byte> input) noexcept;`

### ExternalSession.hpp

Include `ue/process/ExternalSession.hpp`; namespace `ue::process`.

- `enum class ESessionAdmissionPhase { Negotiation, Invocation, Effect };`
- `using SessionAdmission = bool (*)(const ExternalProcess&, const information::ExtensionId&, const contributions::ContributionDescriptor*, ESessionAdmissionPhase, void*) noexcept;`

**struct SSessionPolicy**

- `SessionAdmission Authorize = nullptr;`
- `void* Context = nullptr;`

**struct SInteractionControl**

- `std::stop_token Stop{};`
- `execution::OptionalDeadline Deadline = std::nullopt;`

**Namespace declarations (continued)**

- `enum class ESessionOpenPhase { Preparation, Launch, Negotiation, Publication };`

**struct SSessionOpenFailure**

- `ESessionOpenPhase Phase;`
- `std::error_code Error;`
- `bool NativeCodeMayHaveRun = false;`
- `std::error_code CleanupError{};`
- `std::optional<SProcessLaunchFailure> LaunchFailure{};`

**Namespace declarations (continued)**

- `enum class EExternalOutcome { NotDispatched, ConfirmedFailure, ConfirmedSuccess, Indeterminate };`

**struct SExternalInvocationFailure**

- `invocation::SInvocationFailure Failure;`
- `EExternalOutcome Outcome = EExternalOutcome::NotDispatched;`
- `std::optional<interaction::ERemoteFailure> RemoteFailure{};`

**Namespace declarations (continued)**

- `using ExternalInvocationResult = std::expected<invocation::InvocationOutputs, SExternalInvocationFailure>;`

**class ExternalSession final**

- `ExternalSession(const ExternalSession&) = delete;`
- `ExternalSession(ExternalSession&&) = delete;`
- `ExternalSession& operator=(const ExternalSession&) = delete;`
- `ExternalSession& operator=(ExternalSession&&) = delete;`
- `[[nodiscard]] static std::expected<std::unique_ptr<ExternalSession>, SSessionOpenFailure> Open(PreparedProcess prepared, information::ExtensionId origin, std::span<const contract::ContractView> contracts, SProcessPolicy processPolicy, SEndpointTransferPolicy transferPolicy, SSessionPolicy sessionPolicy, SInteractionControl control = {});`
- `[[nodiscard]] bool IsActive() const noexcept;`
- `[[nodiscard]] std::uint64_t ProcessId() const noexcept;`
- `[[nodiscard]] std::span<const contributions::SContributionRegistration> Entries() const noexcept;`
- `[[nodiscard]] TResult<std::vector<contributions::SContributionRegistration>> Discover(const contributions::SContributionQuery& query = {}) const;`
- `[[nodiscard]] ExternalInvocationResult Invoke(const contributions::ContributionBinding& binding, contract::ArgumentSequenceView inputs, SSessionPolicy sessionPolicy, invocation::SInvocationPolicy policy = {}, SInteractionControl control = {});`
- `[[nodiscard]] ExternalInvocationResult InvokeProtected(const contributions::ContributionBinding& binding, contract::ArgumentSequenceView inputs, SSessionPolicy sessionPolicy, authority::EffectBindings effects, authority::AuthorityScopeView scope, invocation::SProtectedInvocationPolicy policy = {}, SInteractionControl control = {});`
- `[[nodiscard]] TResult<std::optional<SProcessExit>> WaitExit(execution::OptionalDeadline deadline = std::nullopt) noexcept;`
- `[[nodiscard]] TResult<std::optional<SProcessExit>> ObserveExit() noexcept;`
- `[[nodiscard]] TResult<void> Close() noexcept;`
