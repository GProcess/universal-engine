# ADR 0007 Platform architecture

**Accepted architectural decision** · Implementation planned · Round 08

Define minimal platform interfaces per domain when a use case needs them. Keep native details in
domain-specific implementations selected by CMake. Develop on Windows first and validate portable
behavior progressively on Linux, initially on x86-64. Make platform, architecture, and feature
support explicit. Add ARM64, other targets, and cross-compilation as feasibility and requirements
justify them.

Native implementations preserve platform semantics and access restrictions. A common contract
needs shared tests and native verification before it can establish equivalent behavior or support.
See the [platform specification](../architecture/platforms.md) for boundaries, constraints, and
the support matrix. This refines the portability direction in [ADR 0001](0001-foundations.md).
