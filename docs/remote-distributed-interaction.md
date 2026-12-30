# Remote distributed interaction

The optional remote profile provides explicit Windows/Linux TCP interaction.
The core and standalone application do not require OpenSSL. Configure the
source with `UE_BUILD_REMOTE_INTERACTION=ON`, or request the installed SDK
component `remote` and link `ue::remote`. OpenSSL 3.0 or later is required
only for the optional consumer. Provision a supported, maintained OpenSSL
installation separately; its shared libraries are not bundled in UE archives.

## Trust and ownership

```mermaid
flowchart LR
    A["Client: explicit identity and certificate"] --> B["TCP / TLS 1.3 / mutual certificate verification"]
    B --> C["Server: exact peer identity and contract"]
    C --> D["Local policy and protected invocation"]
    D --> E["Local resource authority"]
```

The host provisions the local certificate/key, trust anchor and exact SHA-256
fingerprint of the expected peer certificate. Certificate chain validation
and a matching fingerprint are both required. A fresh incarnation is
generated for each instance. Logical identities, incarnations, certificates,
roles, exact protected scalar contract and quota must match during session
negotiation. No automatic discovery, certificate enrollment, cloud,
trust-store import, downgrade, resumption or TLS early data is supported.
Key provisioning and certificate lifecycle remain the host's responsibility.
The profile supports a leaf certificate directly trusted or issued by the
explicit trust anchor; intermediate-chain provisioning is not provided.

Use `RemoteListener::Open` with an explicit numeric IPv4/IPv6 address,
`Accept` or `RemoteEndpoint::Connect` with credentials and a monotonic
deadline, then `RemoteSession::Open` with the provisioned identities and
policy. The listener admits at most one active accepted connection and has
a bounded backlog. The TLS adapter uses nonblocking sockets, bounded BIO
buffers, a capped certificate list and a finite deadline (at most 60 seconds).
The session accepts at most 64 correlated requests and 1024-byte frame bodies.
Clients and hosts control the total number of listeners and connections.
Operations are serialized per session; destruction requires quiescence.

The executing instance alone grants authority and checks it at effect time.
Authentication, peer identity and remote requests never create local grants.
A refusal before dispatch is distinguished from a confirmed success and an
indeterminate effect. Interrupted or malformed transport is closed, no
request is automatically retried, and duplicate/out-of-order requests on a
session are rejected. There is no durable cross-session deduplication.

## Qualification

The independent process fixture explicitly exchanges public fixture
certificates and identities via a trusted temporary directory; private keys
remain in their originating processes. This is a test orchestrator, not
product discovery. IPv4 and IPv6 loopback, certificate trust and pinning,
contract/identity mismatch, policy denial, local grant absence/revocation,
interruptions, replay, malformed requests, quotas and concurrent callers
are exercised. Loopback does not establish WAN latency or real-world
cross-host deployment guarantees. Timing compares equal TLS/negotiation/
protected invocation workloads, including TCP connection and authentication.
Allocation tracking measures C++ allocation operators, not OpenSSL's
internal C allocator or kernel socket buffers. The optional module requires
native qualification before being considered integrated.

### Explicit two-host example

The optional SDK example accepts
`--two-host ROLE DIRECTORY SCENARIO SERVER_IPV4` on both participants.
Use only an authorized isolated link and trusted controller. Supply
`server` or `client`, a fresh private directory on each system and the
same numeric private IPv4 server address. The server binds that address
and publishes an ephemeral port. The client connects to that address
and the provisioned port. An address alone grants no authority.

Start both roles. The controller checks each role's public file
(`server` or `client`) and atomically places a copy in the opposite
directory under the original name. Keep the 98-byte header and PEM
certificate intact. Protect this channel against substitution. No key
file is exchanged. The example allows 45 seconds for publication lookup
and a separate 12-second active deadline. Stop and clean both roles and
directories if preparation fails. Use new processes for reconnection.

| Scenario | Expected observation |
| --- | --- |
| `good` | Input 41 returns 42 and the server records one effect. |
| `wrong-pin`, `wrong-trust` | Authentication fails with no effect. |
| `stale`, `version` | Session negotiation fails with no effect. |
| `no-grant` | No dispatch and zero effects. |
| `revoked` | Indeterminate outcome despite zero effects in this controlled trial. |
| `quota` | Two successful requests and refusal of a third, with two effects. |

Reverse roles and repeat with fresh identities. Correlate each pair's
results with the build, unique trial label and request order. The
effect count belongs to this test fixture. It cannot resolve an unknown
production outcome. A VM administered by its peer can test different
kernels and network stacks but provides no independent administrator.

## Installed public declaration reference

The public CertificatePin alias is an array<unsigned char, 32>. STlsCredentials
contains borrowed X509* LocalCertificate, EVP_PKEY* LocalKey, X509* TrustAnchor
(all default null) and CertificatePin PeerPin (zero by default). These aliases
expose the selected OpenSSL dependency; detail implementation types are not
independent extension points. The endpoint and listener declarations are
available under the supported native platform guards. Numeric addresses only;
port zero is an ephemeral listener request. TLS credential validation and exact
pin checks establish transport evidence, not business authority. The session
owns its endpoint, negotiates exact identities and selected contract with
explicit limits and live authorization; ServeOne applies local protected
authority. Serialize use, preserve owners, and do not retry an uncertain
invocation as though no effect occurred.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### RemoteEndpoint.hpp

Include `ue/instance/RemoteEndpoint.hpp`; namespace `ue::instance::remote`.

- `using CertificatePin = detail::CertificatePin;`
- `using STlsCredentials = detail::STlsCredentials;`
- `enum class EAddressFamily { IPv4, IPv6 };`

**struct SAddress**

- `EAddressFamily Family = EAddressFamily::IPv4;`
- `std::array<unsigned char, 16> Bytes{};`
- `std::uint16_t Port = 0;`
- `std::uint32_t Scope = 0;`

**class RemoteEndpoint final**

- `RemoteEndpoint(const RemoteEndpoint&) = delete;`
- `RemoteEndpoint& operator=(const RemoteEndpoint&) = delete;`
- `[[nodiscard]] static detail::Result<std::unique_ptr<RemoteEndpoint>> Connect(SAddress address, STlsCredentials credentials, execution::Deadline deadline, std::stop_token stop = {});`
- `[[nodiscard]] bool HasValue() const noexcept;`
- `[[nodiscard]] const CertificatePin& LocalPin() const noexcept;`
- `[[nodiscard]] const CertificatePin& PeerPin() const noexcept;`
- `[[nodiscard]] bool IsServer() const noexcept;`
- `[[nodiscard]] execution::Deadline Deadline() const noexcept;`
- `void Close() noexcept;`
- `[[nodiscard]] boundary::SLocalTransferProgress Read(std::span<std::byte> bytes, std::stop_token stop = {}, execution::OptionalDeadline deadline = std::nullopt) noexcept;`
- `[[nodiscard]] boundary::SLocalTransferProgress Write(std::span<const std::byte> bytes, std::stop_token stop = {}, execution::OptionalDeadline deadline = std::nullopt) noexcept;`

**class RemoteListener final**

- `RemoteListener(const RemoteListener&) = delete;`
- `RemoteListener& operator=(const RemoteListener&) = delete;`
- `[[nodiscard]] static detail::Result<std::unique_ptr<RemoteListener>> Open(SAddress address);`
- `[[nodiscard]] SAddress BoundAddress() const noexcept;`
- `[[nodiscard]] detail::Result<std::unique_ptr<RemoteEndpoint>> Accept(STlsCredentials credentials, execution::Deadline deadline, std::stop_token stop = {});`

### RemoteSession.hpp

Include `ue/instance/RemoteSession.hpp`; namespace `ue::instance::remote`.

- `namespace wire = process::interaction;`
- `inline constexpr SVersion RemoteProfileV1{1, 0, 0};`

**struct SRemoteIdentity**

- `Identity Logical{};`
- `Identity Incarnation{};`
- `CertificatePin Certificate{};`
- `bool operator==(const SRemoteIdentity&) const = default;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline TResult<SRemoteIdentity> NewIdentity(Identity logical, X509* certificate) noexcept;`
- `using RemoteAuthorize = bool (*)(const SRemoteIdentity&, const SRemoteIdentity&, const wire::SDescriptionView&, EPhase, void*) noexcept;`

**struct SRemotePolicy**

- `RemoteAuthorize Authorize = nullptr;`
- `void* Context = nullptr;`

**struct SRemoteLimits**

- `std::uint32_t Requests = 0;`
- `execution::Deadline Deadline{};`

**struct SRemoteFailure**

- `EOutcome Outcome;`
- `std::error_code Error;`

**struct SRemoteServeReceipt**

- `std::uint64_t Request;`
- `EOutcome Outcome;`

**class RemoteSession final**

- `RemoteSession(const RemoteSession&) = delete;`
- `RemoteSession& operator=(const RemoteSession&) = delete;`
- `RemoteSession(RemoteSession&&) = delete;`
- `RemoteSession& operator=(RemoteSession&&) = delete;`
- `[[nodiscard]] static TResult<std::unique_ptr<RemoteSession>> Open(std::unique_ptr<RemoteEndpoint> endpoint, SRemoteIdentity local, SRemoteIdentity peer, const wire::SDescriptionView& selected, SRemotePolicy policy, SRemoteLimits limits, std::stop_token stop = {});`
- `[[nodiscard]] bool IsActive() const noexcept;`
- `[[nodiscard]] TResult<void> Close() noexcept;`
- `[[nodiscard]] std::expected<std::uint64_t, SRemoteFailure> Invoke(const contributions::ContributionBinding& binding, std::uint64_t input, SRemotePolicy policy, std::stop_token stop = {});`
- `[[nodiscard]] std::expected<SRemoteServeReceipt, SRemoteFailure> ServeOne(const contributions::ContributionBinding& binding, const invocation::ProtectedInvocationEndpoint& endpoint, authority::AuthorityScopeView scope, invocation::SProtectedInvocationPolicy localPolicy, SRemotePolicy policy, std::stop_token stop = {});`
