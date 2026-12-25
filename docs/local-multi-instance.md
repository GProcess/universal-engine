# Local multi-instance interaction

Task 068. Optional C++23 component `ue/instance/LocalInstance.hpp` and
`ue/instance/LocalSession.hpp`. The initial versioned profile is for
trusted independent same-user instances on supported Linux and Windows.
No central coordination, mandatory discovery service, background worker,
implicit authority, remote transport or change to the minimal core.

## Identity and explicit discovery

A trusted host assigns the 32-byte nonzero logical identity and calls
`NewInstance` for a fresh independent 32-byte cryptographic incarnation
and current native process ID. The host must not reuse an incarnation.
The public descriptor is not a credential. The public publication codec
uses exactly 80 bytes: UEIP magic (4), major 1 and minor 0 (two big-endian
16-bit fields), logical and incarnation IDs (32 bytes each), native PID
(8 bytes, big-endian). Malformed, zero or unsupported descriptors are
refused. The codec is structural, not a discovery trust proof. A one-shot `LocalListener`
binds the incarnation-derived rendezvous, then `Publish` returns the
descriptor. The peer obtains that exact descriptor by an explicitly
selected host discovery mechanism and supplies it to `Connect`. The
listener separately receives the expected client descriptor. The module
does not scan the system or mandate a registry. In the controlled test,
two independently launched processes publish only their public descriptors
through a fixture directory; production descriptor distribution is a
trusted host responsibility.

Linux uses an abstract AF_UNIX stream socket with close-on-exec and
nonblocking descriptors, one waiting connection, and SO_PEERCRED checks
of the expected process ID and effective user. No filesystem socket entry
or unlink race. Windows uses a first-instance duplex overlapped byte pipe,
protected current-user DACL, remote-client rejection, no inherited handles
and the native peer PID check. Unexpected peers, name collisions, absent
endpoints, stale publication and unsupported environments are refused.
Acceptance consumes the listener; no implicit retry or reconnect.
Connect and accept require explicit monotonic deadlines no more than
60 seconds in the future.
The native trust model does not defend an already compromised same-user
process, transferred endpoint by a trusted owner, or stolen secret.

## Explicit mutual authentication and negotiation

A trusted host separately provisions a nonzero, high-entropy 256-bit
pairwise secret for exactly the authorized association. No passwords,
public keys masquerading as secrets, automatic enrollment, persistence,
or secret transmission. The initial peer authentication uses native
HMAC-SHA-256 (Linux AF_ALG and Windows CNG) and the system CSPRNG.
Unavailable crypto is a refusal, never a weaker fallback. The host
maintains the secret's lifetime and secure provisioning; the session does
not store it or retain authorization callback context.

```mermaid
sequenceDiagram
    participant C as Independent<br/>client
    participant S as Independent<br/>server
    Note over C,S: Exact expected descriptors,<br/>native peer checks,<br/>initial local admission
    C->>S: Hello: fresh client nonce
    S->>C: Challenge: fresh server nonce<br/>and server MAC
    C->>S: Client proof MAC<br/>after local authorization
    S->>C: Finish MAC<br/>after local authorization
    Note over C,S: Exact capability and version<br/>bound to both authenticated<br/>incarnations
    C->>S: Correlated scalar invocation
    S->>S: Current local policy,<br/>M03 binding and protected<br/>effect authorization
    S->>C: Validated result<br/>or explicit failure
```

All messages use the existing bounded UEBF frame, semantic identity
`ue.instance.local` version 1.0.0, bytes representation 1.0.0, body limit
1024 bytes. Payload begins with a one-byte kind. Hello/Proof/Finish carry
32 bytes; Challenge carries 64 bytes (nonce and MAC). The canonical
HMAC transcript is a zero-padded 32-byte protocol domain
`ue.instance.local/1.0.0`, client descriptor (72 bytes), server descriptor
(72 bytes), client/server nonces (32 bytes each), exact 409-byte M06
contribution description, 4-byte big-endian quota and a one-byte distinct
MAC role (Challenge=2, Proof=3, Finish=4). Descriptors are logical ID,
incarnation, and 8-byte big-endian PID. Proofs cover both expected
incarnations, nonces, exact contribution/contract versions and quota.
Fresh challenges and role separation reject stale and reflected proofs.
The initial negotiation selects one explicitly configured protected
scalar contribution; no unbounded catalog or implicit version conversion.
Authentication does not grant authorization or encrypt the local stream.

## Local invocation and authority

The client validates the exact selected M03 binding, scalar input and
returned output against its own canonical definitions. Server validates
the exact binding, complete effect/authority declarations, one effect and
one or more authority requirements, and invokes the host-owned M03
`ProtectedInvocationEndpoint` with its local authority scope. Only required
uint64 input/output arguments are admitted. The wire carries no native
pointer, grant, handle, arbitrary executable or representation layout.
The local peer policy is mandatory before initial admission, after proof
and before each invocation. M03 effect-time revocation remains effective.

Invoke (5) and Result (6) carry 8-byte big-endian request ID and scalar;
Refused (7) and Uncertain (8) carry the request ID only. Request IDs start
at one and strictly increase. Both endpoints negotiate the same 1–64
request limit and independently enforce a finite monotonic session
deadline (at most 60 seconds); fixed-size frames bound wire consumption.
Synchronous calls serialize through an atomic operation gate; concurrent
invocation or close is refused. No background queue, no implicit retry.
Quiesce before destruction. Host behavior must cooperate with cancellation:
a synchronous native effect itself is not guaranteed interruptible.

An authenticated refusal before behavior entry reports NotDispatched.
A completed, validated result reports ConfirmedSuccess. A lost or invalid
reply after possible dispatch, or a failure after local behavior entry,
is Indeterminate, not proof of rollback. On ambiguous/protocol/transport
failure the session is invalidated. No automatic replay. A new incarnation
requires new explicit discovery and trust checks.

## Qualification

The controlled independent-process test covers native HMAC known-answer,
random incarnation renewal, exclusive publication, positive cooperation,
wrong key, wrong PID, stale incarnation, incompatible contract version,
initial/final policy refusal, missing/revoked local authority, invocation
refusal, deterministic reply loss after an effect, replay, invalid message,
quota, concurrent call and expiry. Native tests and installed SDK example
use the same fixtures. Paired Release timing/allocation programs compare
explicit direct authenticated framing/M03 validation to the owning session
for the same independently started server, handshake, protected scalar
effect, result validation and cleanup; native rendezvous acquisition and
test fixture setup are outside the measured region. Seven interleaved pairs
follow two warmups. Qualification and independent distributions are
required before integration.

References: [Windows CNG HMAC](https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptcreatehash),
[overlapped pipe connection](https://learn.microsoft.com/en-us/windows/win32/api/namedpipeapi/nf-namedpipeapi-connectnamedpipe),
[Linux kernel crypto userspace interface](https://docs.kernel.org/crypto/userspace-if.html).

## Installed public declaration reference

Publication is bounded rendezvous metadata, not authenticated identity or
permission. The listener consumes its rendezvous on all Accept outcomes. The
session binds exact distinct local and peer identities, a selected contract
description, pairwise authentication, finite request/deadline limits and fresh
host authorization. Open consumes the endpoint. Invoke and ServeOne are
serialized synchronous operations; the server's local protected invocation and
grants remain authoritative. Failure distinguishes known refusal/completion
from uncertain outcome; do not replay an effect on an invalidated channel. Keep
borrowed definitions and policy context alive.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### LocalInstance.hpp

Include `ue/instance/LocalInstance.hpp`; namespace `ue::instance`.

- `using Identity = std::array<std::byte, 32>;`
- `using PairwiseSecret = std::array<std::byte, 32>;`

**struct SInstance**

- `Identity Logical{};`
- `Identity Incarnation{};`
- `std::uint64_t Process = 0;`
- `bool operator==(const SInstance&) const = default;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline TResult<SInstance> NewInstance(const Identity& logical) noexcept;`
- `inline constexpr std::size_t PublicationSize = 80;`
- `using Publication = std::array<std::byte, PublicationSize>;`
- `[[nodiscard]] inline TResult<Publication> EncodePublication(const SInstance& instance) noexcept;`
- `[[nodiscard]] inline TResult<SInstance> DecodePublication(std::span<const std::byte> bytes) noexcept;`

**class LocalListener final**

- `LocalListener(const LocalListener&) = delete;`
- `LocalListener& operator=(const LocalListener&) = delete;`
- `LocalListener(LocalListener&& other) noexcept;`
- `LocalListener& operator=(LocalListener&&) = delete;`
- `~LocalListener();`
- `[[nodiscard]] static TResult<LocalListener> Open(const SInstance& local) noexcept;`
- `[[nodiscard]] TResult<SInstance> Publish() const noexcept;`
- `[[nodiscard]] TResult<boundary::LocalEndpoint> Accept(const SInstance& peer, execution::Deadline deadline) noexcept;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline TResult<boundary::LocalEndpoint> Connect(const SInstance& local, const SInstance& published, execution::Deadline deadline) noexcept;`

### LocalSession.hpp

Include `ue/instance/LocalSession.hpp`; namespace `ue::instance`.

- `namespace wire = process::interaction;`
- `inline constexpr SVersion LocalProfileV1{1, 0, 0};`
- `inline constexpr std::uint32_t MaximumRequests = 64;`
- `inline constexpr auto MaximumSessionDuration = std::chrono::seconds{60};`
- `enum class EPhase { Initial, Authenticated, Invocation };`
- `using LocalAuthorize = bool (*)(const SInstance&, const SInstance&, const wire::SDescriptionView&, EPhase, void*) noexcept;`

**struct SLocalPolicy**

- `LocalAuthorize Authorize = nullptr;`
- `void* Context = nullptr;`

**struct SLocalLimits**

- `std::uint32_t Requests = 0;`
- `execution::Deadline Deadline{};`

**Namespace declarations (continued)**

- `enum class EOutcome { NotDispatched, ConfirmedSuccess, Indeterminate };`

**struct SLocalFailure**

- `EOutcome Outcome;`
- `std::error_code Error;`

**struct SServeReceipt**

- `std::uint64_t Request;`
- `EOutcome Outcome;`

**class LocalSession final**

- `LocalSession(const LocalSession&) = delete;`
- `LocalSession& operator=(const LocalSession&) = delete;`
- `LocalSession(LocalSession&&) = delete;`
- `LocalSession& operator=(LocalSession&&) = delete;`
- `[[nodiscard]] static TResult<std::unique_ptr<LocalSession>> Open(boundary::LocalEndpoint endpoint, SInstance local, SInstance peer, bool server, const wire::SDescriptionView& selected, const PairwiseSecret& key, SLocalPolicy policy, SLocalLimits limits, std::stop_token stop = {});`
- `[[nodiscard]] bool IsActive() const noexcept;`
- `[[nodiscard]] TResult<void> Close() noexcept;`
- `[[nodiscard]] std::expected<std::uint64_t, SLocalFailure> Invoke(const contributions::ContributionBinding& binding, std::uint64_t input, SLocalPolicy policy, std::stop_token stop = {});`
- `[[nodiscard]] std::expected<SServeReceipt, SLocalFailure> ServeOne(const contributions::ContributionBinding& binding, const invocation::ProtectedInvocationEndpoint& endpoint, authority::AuthorityScopeView scope, invocation::SProtectedInvocationPolicy localPolicy, SLocalPolicy policy, std::stop_token stop = {});`
