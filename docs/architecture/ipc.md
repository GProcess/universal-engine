# Local IPC and protocol specification

**Accepted architecture** · v0.1.0 implementation planned

[ADR 0006](../decisions/0006-local-ipc-and-protocol.md) records the decision. The
[security architecture](../security/architecture.md#identity-and-transport) defines trust and
authorization requirements, and the [core contracts](core-contracts.md#data-and-types) define
business types independently of the wire format.

## Transport and trust

- Use minimal common interfaces over Windows Named Pipes on Windows and Unix Domain Sockets on
  compatible Unix-like systems. Accept strictly local IPC connections. TCP listeners are outside
  this profile. Prefer native APIs and adopt established libraries when justified.
- Contextualize endpoint identities by OS user and engine instance. Detect collisions explicitly.
  Protect endpoints with platform-appropriate ACLs or permissions. Reject remote access and
  unauthorized connections.
- Authenticate clients through trustworthy OS identity tied to the native connection. Verify
  endpoint ownership and server identity under the platform trust model. Apply per-operation
  authorization before dispatch. Rely initially on appropriate native transport protections and
  introduce encryption when the threat model justifies it.

**Target IPC layers.** A client verifies the local server endpoint. The server verifies the caller,
checks the frame size before processing the payload, and authorizes the operation before dispatch.
The diagram groups responsibilities and leaves native verification mechanisms open.

```mermaid
flowchart LR
    accTitle: Target local IPC layers and trust boundaries
    accDescr: The client checks endpoint ownership. The engine verifies the OS caller, validates message framing and JSON-RPC, and authorizes the operation before dispatch.
    client["Local client verifies server endpoint"]
    subgraph engine ["Engine trust boundary"]
        transport["Native local transport and caller identity"]
        framing["Bounded size-prefix framing"]
        rpc["UTF-8 JSON and JSON-RPC profile"]
        decision["Per-operation authorization"]
        transport --> framing
        framing --> rpc
        rpc --> decision
    end
    operation["Authorized capability or runtime operation"]
    client -->|Local connection| transport
    decision -->|Explicit grant| operation
```

## Framing, representation, and compatibility

- Use a fixed-length size prefix. Validate the declared size before significant allocation or
  payload processing. Bound message sizes, connections, request counts, and applicable deadlines.
- Start with UTF-8 JSON and add binary formats only when justified. Define numeric representations
  per contract and preserve the precision of `int64` and `uint64` values, including for JavaScript
  clients. The mapping for those values on the wire remains open.
- The initial [JSON-RPC 2.0](https://www.jsonrpc.org/specification) profile supports individual
  request-response calls and excludes notifications and batches. A JSON-RPC notification receives
  no JSON-RPC response. Version the engine application protocol independently of the engine
  release and the JSON-RPC specification version. Verify compatibility minimally at first and add
  richer negotiation when required.
- Use opaque textual request identifiers for supported calls. A response carries the request
  identifier when it can be detected. When an error response is appropriate and the request
  identifier cannot be detected, JSON-RPC 2.0 specifies a `null` identifier. Correlation carries
  no automatic retry or deduplication guarantee.
- Reject malformed or out-of-profile messages before business dispatch. Rejected or malformed
  requests must produce no unauthorized business effects. Necessary
  [security audit events](../security/architecture.md#extension-trust-secrets-and-audit) and
  transport-level handling, such as closing a connection, are permitted. Use structured error
  responses where appropriate under JSON-RPC semantics.

## Sessions and outcomes

Support reusable connections and short-lived CLI sessions with clean closure. Allow one active
request per connection initially. Add multiplexing only when justified.

Specify disconnect behavior per operation. Cancellation and retry guarantees require an explicit
contract. Mutations have no automatic retry. Define idempotency where needed. A lost response
can leave the operation outcome indeterminate. See the [consistency rules](../vision/subsystems.md#architectural-consistency).

When possible, acknowledge an authorized shutdown request before closing its connection. An
acknowledgment records acceptance of shutdown. Completion belongs to the
[runtime lifecycle](runtime.md#execution-and-shutdown-guarantees).

## Verification and open details

Plan unit and interprocess tests for compatibility, framing and resource limits, fragmented
messages, malformed input, clean disconnects, and shutdown acknowledgment. Exercise denied
connections, denied operations, and excluded message features. Verify that rejection produces no
unauthorized business effects and that notification rejection produces no JSON-RPC response.
Add fuzzing progressively at parser and protocol boundaries.

The [detailed design backlog](overview.md#open-design-questions) retains endpoint names and discovery,
peer verification, ownership and impersonation defenses, prefix width and byte order, numeric limits,
RPC methods and schemas, the compatibility handshake, JSON library and integer representations,
exact wire error mapping, connection closure behavior, request correlation details, shutdown
acknowledgment, and concurrency mechanisms.
