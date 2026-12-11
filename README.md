# Universal Engine

Universal Engine is an open-source project for extensible computing and orchestration across devices, applications and services. Its long-term scope is open-ended; the current release is a repository bootstrap, not a working daemon.

## Build and test

Requirements: CMake 3.25 or newer, Ninja, and a C++23 compiler with `std::expected` support. On Windows, use an x64 MSVC developer shell.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Run `build/debug/universal --version` (on Windows, `build/debug/universal.exe --version`). Use the `release` preset for an optimized build. There are no third-party runtime dependencies at this stage. The vcpkg manifest is reserved for future dependencies; no toolchain file is required yet.

## Documentation

- [Architecture](docs/architecture/overview.md)
- [Architecture decisions](docs/decisions/0001-foundations.md)
- [Threat model](docs/security/threat-model.md)
- [Capability catalog](docs/capabilities.md)
- [Contributing](CONTRIBUTING.md)
- [Roadmap](ROADMAP.md)

Licensed under [Apache-2.0](LICENSE).
