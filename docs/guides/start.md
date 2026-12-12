# Build and run 0.0.1

Start from a trusted source checkout in a writable directory. Use an ordinary user account.
You need CMake 3.25+, Ninja, C++23 with `std::expected`, standard threading and platform
development headers. No package restore, Python, network, editor or elevated shell is required
for the engine. Tests execute repository code. Native tests read local system information,
including hostname. Use OFF if those reads are inappropriate.

- **Windows x64** · Open a developer PowerShell with the x64 MSVC environment and Windows
  SDK configured. Check `Get-Command cl,cmake,ninja` and `$env:VSCMD_ARG_TGT_ARCH`.
- **Linux x64** · Use a shell with GCC, matching libstdc++ and development tools.
  Check `g++ --version`, `cmake --version`, `ninja --version` and `uname -m`.
  Use a Linux-native source and build directory in WSL. Use `export CXX=g++`
  before first configure if multiple compilers are installed.

## Run the presets

From the repository root use a separate build directory per compiler and configuration.
The commands below explicitly set the default native mode because CMake caches it.

```sh
cmake --preset debug -DUNIVERSAL_SYSTEM_NATIVE=AUTO
cmake --build --preset debug
ctest --preset debug --output-on-failure
cmake --preset release -DUNIVERSAL_SYSTEM_NATIVE=AUTO
cmake --build --preset release
ctest --preset release --output-on-failure
```

Expect 21 passing tests in each compatible configuration, including three native tests.
AUTO checks the compiler target and pointer width. Unsupported systems or architectures
omit the native library and those tests. ON requires Windows or Linux x64 and fails configure
otherwise. The check excludes ARM64EC. Other spellings fail. See
[selection logic](../../CMakeLists.txt) and [validation scope](../architecture/platforms.md).
Omission alone establishes no other platform support.

For the portable subset use this separate Debug build. Expect 18 passes, no native library,
no native stub and no native registration. Runtime and controlled registry examples still work.

```sh
cmake --preset debug -B build/doc001-off -DUNIVERSAL_SYSTEM_NATIVE=OFF
cmake --build build/doc001-off
ctest --test-dir build/doc001-off --output-on-failure
```

## Try the CLI

In PowerShell run the following. Inspect `$LASTEXITCODE` immediately after a command.

```powershell
.\build\debug\universal.exe --help
.\build\debug\universal.exe --version
.\build\debug\universal.exe --invalid
```

In a Linux shell use the commands below. Inspect `$?` immediately after a command.

```sh
./build/debug/universal --help
./build/debug/universal --version
./build/debug/universal --invalid
```

Help and no arguments print `Usage: universal [--help | --version]`. Version prints
`Universal Engine 0.0.1`. Both succeed with exit 0. The deliberate invalid call prints
`Invalid arguments. Use --help.` to stderr and exits 2. These are the only CLI functions.

Continue with a [trusted host](host.md) or [troubleshoot and clean up](troubleshooting.md).
See [verification](../evidence/local.md) for exercised toolchains.
