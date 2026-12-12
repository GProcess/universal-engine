# Universal Engine

Universal Engine is an Apache-2.0 open-source project for individuals, professionals, and
enterprises. It is a general-purpose computing, integration, and orchestration engine with a
portable C++23 core. The public GitHub project uses the repository name `universal-engine`.

The engine aims to support an open-ended range of computing domains, software, devices, protocols,
and capabilities. It will add native capabilities and integrate existing software, services, and
hardware where they meet the need, within platform, permission, licensing, and hardware limits.

The bootstrap provides a library version API and a CLI with help and version commands. The portable
[`Error` and `Result<T>` contracts](docs/architecture/core-contracts.md#portable-c-contract) are
integrated through PR #4. PR #5 integrated the portable
[System Provider contract](docs/architecture/system-provider.md). PR #6 integrated native C++ reads
for Windows x64 and Linux x64. PR #7 integrated the
[C++ lifecycle library](docs/architecture/runtime.md#lifecycle-and-ownership)
for trusted hosts. PR #8 integrated a local [capability registry](docs/architecture/registry.md)
with authorized typed reads and provider activation. Hosts supply trusted identity and policy.
The daemon, production grants and public controls remain planned.
See the [capability catalog](docs/capabilities.md) for status and the [roadmap](ROADMAP.md) for
development priorities.

## Build and test

Use CMake 3.25 or newer, Ninja, and a C++23 compiler with `std::expected` support. On Windows,
use an x64 MSVC developer shell.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug --output-on-failure
```

Run `build/debug/universal --version` (on Windows, `build/debug/universal.exe --version`). Use the
`release` preset for an optimized build. The build needs no third-party dependencies or vcpkg
toolchain. Link hosts to `Universal::Runtime` for lifecycle support. It uses standard threading
and works with `UNIVERSAL_SYSTEM_NATIVE=OFF`. Link `Universal::Registry` for generic dispatch and
`Universal::SystemRegistry` for the portable System Provider adapter. The CLI still links only to Core.
On compatible targets, the presets build `Universal::SystemNative` and its tests by
default. See [native build and usage](docs/architecture/system-provider.md#native-build-and-usage)
for the C++ factory and build modes, and the [contribution guide](CONTRIBUTING.md) for checks.

## Documentation

Start at the [documentation portal](docs/README.md) for tutorials, contracts and evidence.

- [Architecture](docs/architecture/overview.md)
- [Architecture decisions](docs/decisions/0001-foundations.md)
- [Threat model](docs/security/threat-model.md)
- [Capability catalog](docs/capabilities.md)
- [Contributing and development standards](CONTRIBUTING.md)
- [Development agent instructions](AGENTS.md)
- [Roadmap](ROADMAP.md)

Licensed under [Apache-2.0](LICENSE).
