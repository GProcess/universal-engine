# Optional operational host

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

The original host entry points are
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
Running, Discovering, Invoking and Stopped. It does not expose a grant to configuration
or the CLI. Trusted host approval binds one exact operation and requirement
to a finite deadline, independently of admission. Each invocation retires
its controlled authority on normal or exceptional exit. Synchronization and
referenced resource lifetimes remain the responsibility of the trusted caller.

## Discovery and lifecycle

See [DL-093-01–06](decisions/093-operational-discovery.md). Enabled host
builds link the native loader privately (CNG on Windows x64, OpenSSL
Crypto and the platform dynamic loader on glibc Linux x64). The default
entry point supplies an empty inventory. It cannot load an arbitrary
file. Product profiles and the installed journey remain Tasks 096–097.

| Command | Observable result |
| --- | --- |
| `inspect --metadata PATH` | Read a single regular file and validate [V1 metadata](../docs/extension-discovery.md) or [schema 2](../docs/extension-dependencies.md). Show the declared identity, version, schema and counts. No trust evaluation or code entry. |
| `list [--config PATH]` | Show declared offers without activation or report an empty inventory. |
| `activate --profile ID [--config PATH]` | Require an exact, unique trusted deployment profile. List active contributions after complete validation, withdraw them and report omitted optional dependencies, released instances and retained modules. |

A private deployment calls RunHost with immutable profile inputs, stable
canonical contracts and independently established observations. The
deployment is responsible for provenance, trusted import closure, process
integrity, loader configuration and path protection as described in the
[native loader contract](../docs/native-extension-loading.md). The host
rechecks the actual protected artifact through the V1 loader. Neither
metadata nor a configuration file can provide these policies. Test-only
binaries assume a controlled build directory and toolchain. They are
never installed or linked into the default application.

```mermaid
flowchart TD
    A["Select one deployment profile"] --> B["Check bounds, trust and dependency plan"]
    B --> C["Prepare and load in dependency order"]
    C --> D["Activate and stage verified leased offers"]
    D --> E["Observe complete catalog"]
    E --> F["Withdraw in reverse dependency order"]
    C -->|Failure| F
    D -->|Failure| F
    F --> G["Report operation and cleanup outcomes"]
```

Discovery runs synchronously. A visitor may copy a listing, request a
tracked lease or withdraw a particular instance. Reentrant mutations
are refused. A live lease blocks final release after withdrawal. The
caller can drop it and explicitly finish the same withdrawal. Close
the request before destroying deployment owners. Failed native attempts
can leave effects and dependent instances can block cleanup. The host
never retries an uncertain native release. A released instance does
not imply unloading the module. No generic invocation is exposed here.

The discovery CTest uses independently built producer variants and checks
entry markers in fresh processes. With benchmarks enabled, build targets
`ue_host_discovery_allocation_benchmarks-run` and
`ue_host_discovery_benchmarks-run` separately. The direct V1 and host
operations each process one module, two owned listings and explicit
retirement. The host additionally validates and maintains its combined
catalog. Setup and marker I/O are excluded from timing. After warmup,
15 alternating samples per role share a process and retain OS references
within the V1 budget. C++ allocation counts exclude native loader and C
allocator internals. No general timing or total memory guarantee follows.
Distribution and installation changes remain deferred to Task 097.
