# Platform architecture and support

**Accepted architecture** · v0.1.0 implementation planned

[ADR 0007](../decisions/0007-platform-architecture.md) sets the platform direction.
The [System Provider specification](system-provider.md) defines the portable interface and the
Task 010 native mappings. The native component is pending integration.

## Implementation boundaries

- Define minimal platform interfaces per domain for concrete needs. Organize implementation files
  by domain, with native implementations selected through CMake. Localize conditional preprocessing.
- Prefer the C++ standard library, followed by native APIs or justified established dependencies.
  Share POSIX behavior only when its semantics are genuinely common. Document meaningful platform
  differences and limitations. Use `std::filesystem` with native adaptations and safe conversions.
- Keep native platform types inside platform-specific implementations. Portable domain contracts
  must remain independent of native platform types. Detect platform features at compile time or
  runtime as needed.
- Adapt execution profiles to restricted platforms. Report unsupported operations and known
  reasons. Implement a capability only where its documented effects and guarantees can be met.

**Target platform boundary.** Shared domain contracts feed minimal native interfaces. CMake selects
the appropriate implementation. Shared contract tests check common behavior and native tests check
platform differences. The diagram does not prescribe a file layout or backend class design.

```mermaid
flowchart LR
    accTitle: Target platform implementation boundaries
    accDescr: A shared domain contract uses a minimal platform interface. CMake selects a native implementation and tests validate common behavior and platform differences.
    domain["Shared domain contract"]
    interface["Minimal platform interface"]
    selection["CMake selects implementation"]
    windows["Native Windows implementation"]
    linux["Native Linux implementation"]
    tests["Shared contract and native platform tests"]
    domain --> interface
    interface -->|Build-time selection| selection
    selection --> windows
    selection --> linux
    tests --> domain
    tests --> windows
    tests --> linux
```

## Support and validation

| Dimension | Evidence it requires |
| --- | --- |
| Source portability | The source configures and builds with the target toolchain. |
| Behavioral portability | A shared contract has verified semantics on each named target. |
| Capability availability | A provider can offer the operation on the current system with applicable conditions met. |
| Tested support | A named feature, platform, architecture, and release or commit have recorded validation. |

Develop first on Windows while progressively validating portable behavior on Linux. Start on
x86-64. Add ARM64 and other architectures according to feasibility and requirements. Introduce
cross-compilation when a target needs it. Combine shared contract tests with native tests and run
them on actual target environments where possible.

| Feature | Windows x64 | Linux x64 |
| --- | --- | --- |
| Bootstrap CLI and version API | Verified in Debug and Release CI | Verified in Debug and Release Ubuntu CI |
| Native C++ System Provider | Local Debug and Release, Windows x64 with MSVC | Local Debug and Release, Fedora 44 WSL x64 with GCC |
| Foreground daemon and configuration | Planned for v0.1.0 | Planned for v0.1.0 |
| Local IPC and JSON-RPC profile | Planned for v0.1.0 | Planned for v0.1.0 |
| Runtime System Provider activation and capability discovery | Planned for v0.1.0 | Planned for v0.1.0 |
| Logging-level control and graceful shutdown | Planned for v0.1.0 | Planned for v0.1.0 |
| Operation authorization and security audit behavior | Planned for v0.1.0 | Planned for v0.1.0 |

See the [capability catalog](../capabilities.md#current-capabilities) for bootstrap evidence and
individual capability status. Native System Provider evidence covers Task 010's real platform
reads and synthetic tests. Task 010 remains pending integration and release qualification.
Planned rows have feature validation pending. macOS, BSD, Android,
iOS, embedded systems, and additional platforms and architectures remain feasibility targets with
no verified support recorded. Update the matrix as combinations are validated. A build establishes
source portability for its configuration. Restricted targets may offer a subset of features.
