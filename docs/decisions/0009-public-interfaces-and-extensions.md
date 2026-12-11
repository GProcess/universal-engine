# ADR 0009 Public interfaces and extensions

**Accepted architectural decision** · Implementation planned · Round 10

Keep typed C++ contracts independent of the C ABI, IPC, and WebAssembly boundaries. Define public
compatibility and ownership explicitly. Add a minimal versioned C ABI when a concrete external
integration requires it. Distinguish stable, experimental, and internal interfaces.

Support trusted native extensions, isolated external processes, and suitable WebAssembly runtimes
when justified. Require versioned manifests, explicit grants, and operation-level authorization.
Separate discovery, installation, authorization, activation, and invocation. Support public,
private, and local sources with a trust policy that preserves offline operation.

The boundaries let integrations evolve and fail independently. The [interface and extension specification](../architecture/extensions.md)
defines their requirements. Concrete ABI, manifest, package, and SDK designs remain open. This
refines [ADR 0001](0001-foundations.md) and [ADR 0005](0005-security-architecture.md).
