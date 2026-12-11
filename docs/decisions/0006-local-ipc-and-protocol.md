# ADR 0006 Local IPC and protocol

**Accepted architectural decision** · Implementation planned · Round 07

Use minimal common transport interfaces with Windows Named Pipes on Windows and Unix Domain
Sockets on compatible Unix-like systems. Scope endpoint identities to the OS user and engine
instance. Keep the first transport strictly local and verify both caller identity and endpoint
ownership under the platform trust model.

Use a restricted JSON-RPC 2.0 request and response profile over UTF-8 JSON with fixed-length
size-prefix framing. Allow one active request per connection. Version the engine application
protocol independently and begin with minimal compatibility verification. Preserve exact
contract-defined numeric values across the wire.

Native transport provides a starting point for local identity and protection. A small protocol
profile makes framing, authorization, compatibility, and disconnect behavior testable before
adding multiplexing, remote transport, or alternative encodings. The [IPC specification](../architecture/ipc.md)
defines the requirements and the details that still need approval. This refines the transport
direction in [ADR 0001](0001-foundations.md) and the trust policy in [ADR 0005](0005-security-architecture.md).
