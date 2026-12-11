# ADR 0001: Project foundations

Status: Accepted (project-level decisions)

Use C++23, CMake, Ninja, vcpkg manifests and Apache-2.0. Develop on Windows first while maintaining a portable core. Target desktop, server, mobile, BSD and embedded platforms where their constraints allow.

Use a modular core with isolated processes, optional native C ABI and WebAssembly extensions, and a decentralized network with an optional coordinator. Support minimal and full distributions. Prefer proven dependencies when justified, combining native capabilities with external adapters.

Use `std::expected` for recoverable errors and handle exceptions at appropriate boundaries. TOML and SQLite or files are the intended configuration and persistence formats. Cloud and AI integrations are optional. External telemetry is opt-in. The daemon runs without elevated privileges; privileged operations belong in a minimal helper. Extensions require explicit permissions and isolation. The first clients are CLI and local API; GUI technology is deferred.

Use English code and documentation, Semantic Versioning, short-lived branches and pull requests, risk-based testing, strict CI, Markdown, Doxygen and ADRs. A public extension registry, private repositories and local installation are long-term goals.

The bootstrap uses no third-party dependencies. Specific transport, concurrency and plugin implementations require separate decisions and evidence.
