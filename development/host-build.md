# Optional operational host (Task 092 candidate)

The legacy executable and core library remain independent of the host.
The initial host is a private application assembly, not an installed SDK
component. Its build is disabled by default.

Provision the pinned MIT-licensed nlohmann/json single header explicitly:

```sh
cmake -DUE_HOST_JSON_HEADER=build/dependencies/host-json/json.hpp -P cmake/ProvisionHostJson.cmake
cmake -S . -B build/host -DUE_BUILD_HOST=ON -DUE_HOST_JSON_HEADER=build/dependencies/host-json/json.hpp
cmake --build build/host
ctest --test-dir build/host -R '^ue[.]host' --output-on-failure
```

Configuration checks the exact SHA-256 digest and copies the verified input
into the private build tree. Configuration does not download dependencies.
The upstream license is retained in licenses/nlohmann-json-3.12.0.txt.

The host accepts no invocation or plugin-loading command. It accepts
`--help`, `--version`, and `check [--config PATH]`. No argument displays
help. The check command validates configuration, starts an empty environment,
checks capacity, and stops it. Example:

```json
{"schema":1,"limits":{"max_contributions":64}}
```

The contribution capacity is an integer from 1 through 1024 (default 64).
Configuration cannot establish authority. The schema rejects unknown or
duplicate fields, unsupported versions, malformed UTF-8, BOM, NUL, extra
documents and over-limit input. The private parser bounds document bytes,
depth, events, and key lengths. The file adapter accepts a checked regular
file, reads at most the byte limit plus one, and has no hard I/O timeout.

The private environment owns its catalog and transitions through Created,
Running, Invoking and Stopped. It does not expose a grant to configuration
or the CLI. Trusted host approval binds one exact operation and requirement
to a finite deadline, independently of admission. Each invocation retires
its controlled authority on normal or exceptional exit. Synchronization and
referenced resource lifetimes remain the responsibility of the trusted caller.

Task 092 remains open until the approved qualification is complete.
Distribution and installation changes remain deferred to Task 097.
