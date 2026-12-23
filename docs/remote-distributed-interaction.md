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
