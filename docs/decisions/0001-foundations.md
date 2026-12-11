# ADR 0001 Project foundations

**Accepted at the project level**

## Decisions

- Maintain Universal Engine as a public Apache-2.0 project for general-purpose computing,
  integration, and orchestration. Use the `universal-engine` repository name and English for all
  project materials, including commit messages.
- Use a portable C++23 core and develop on Windows first. Standardize on CMake, Ninja, and vcpkg
  manifest mode. Add a dependency only when justified. Use `std::expected` for expected failures and
  contain exceptions at appropriate boundaries.
- Build toward a modular, headless-first and API-first engine. Combine native capabilities with
  external adapters. Use the CLI and local API as initial interfaces, isolate processes when needed,
  and support minimal and full distributions.
- Favor local-first, offline-capable operation. The networking direction is decentralized with an
  optional coordinator. Cloud integrations and both local and remote AI integrations are optional.
- Provide extension boundaries through a stable C ABI, IPC, and WebAssembly, with defined APIs for
  multiple languages and support for public, private, and local sources.
- Use TOML for configuration and SQLite or files for persistence where appropriate.
- Apply secure defaults and least privilege. Keep the daemon unprivileged, authorize capability
  requests before provider execution, and require opt-in for external telemetry. Require explicit,
  least-privilege permission grants for every extension, including trusted native extensions.
  Isolate untrusted extensions and document the trust assumptions for in-process native code. The
  [threat model](../security/threat-model.md#extension-permissions-and-trust) distinguishes
  declarations, grants, enforcement, and trust assumptions.
- Use trunk-based development, Semantic Versioning, Conventional Commits, risk-based testing, and
  strict CI. Maintain Markdown documentation, Doxygen-compatible API documentation, and ADRs.
  See the [contribution guide](../../CONTRIBUTING.md) for development standards.

## Scope and open decisions

The bootstrap uses no third-party dependencies. The [architecture overview](../architecture/overview.md)
describes the intended boundaries, and the [roadmap](../../ROADMAP.md) sequences their implementation.
Graphical interface technology, specific protocols, concurrency mechanisms, and extension API and
packaging details are open. Choose the permission grant and enforcement mechanisms when designing
the relevant extension boundary. Review those decisions against real use cases before implementation.
