# Platform architecture and support

**Accepted architecture** · v0.1.0 implementation planned

[ADR 0007](../decisions/0007-platform-architecture.md) sets the platform direction.
The [System Provider specification](system-provider.md) defines the portable interface and the
Task 010 native mappings. PR #6 integrated the native component.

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
| [DD004 lifecycle](runtime.md#lifecycle-and-ownership) | Local MSVC x64 Debug and Release | Local GCC x64 Debug and Release on Fedora WSL |
| Foreground daemon and configuration | Planned for v0.1.0 | Planned for v0.1.0 |
| Local IPC and JSON-RPC profile | Planned for v0.1.0 | Planned for v0.1.0 |
| [DD005 registry](registry.md) and System Provider activation | Local MSVC x64 | Local GCC x64 on Fedora WSL |
| Daemon logging-level control and graceful shutdown | Planned for v0.1.0 | Planned for v0.1.0 |
| Production identity, grants and security audit | Planned for v0.1.0 | Planned for v0.1.0 |

See the [capability catalog](../capabilities.md#current-capabilities) for bootstrap evidence and
individual capability status. Native System Provider evidence covers Task 010's real platform
reads and synthetic tests. [Post-merge CI #21](https://github.com/GProcess/universal-engine/actions/runs/48982510119)
verified ten CTests per configuration after PR #6.

PR #7 integrated Task 011. Both hosts exercise Debug and Release with
`AUTO` and Debug with `OFF`. The lifecycle tests use controlled components, real threads, a real
steady-clock expiry, deterministic clock readings and isolated allocation failures. No daemon,
production authorization or release qualification is implied.

PR #8 integrated Task 012. See the [CI ledger](../evidence/README.md#integration).
Debug and Release AUTO exercise the native registry path.
Debug OFF exercises the same controlled policies and providers without SystemNative.
See [DD005 verification](registry.md#verification) for the limits of this evidence.
Planned rows have feature validation pending. macOS, BSD, Android,
iOS, embedded systems, and additional platforms and architectures remain feasibility targets with
no verified support recorded. Update the matrix as combinations are validated. A build establishes
source portability for its configuration. Restricted targets may offer a subset of features.
