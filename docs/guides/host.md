# Run a trusted C++ host

Complete the [first build](start.md). Use the same compiler, architecture, standard library,
build mode and runtime library throughout. Run from the repository root. No extra privileges
or system reads are needed for [this tested program](../../examples/host.cpp).
It uses synthetic measurements, ASCII identifiers, fixed inputs and two trusted fixtures.
Do not pass untrusted configuration, commands or identity objects into this example.

## Compile and run

In the x64 developer PowerShell, use the Debug runtime and libraries.

```powershell
cl /nologo /std:c++latest /EHsc /W4 /WX /MDd /Iinclude examples/host.cpp /Fobuild/debug/host.obj /Febuild/debug/host.exe /link /LIBPATH:build/debug universal_system_registry.lib universal_registry.lib universal_runtime.lib universal_core.lib
.\build\debug\host.exe
```

With GCC use the libraries in dependency order.

```sh
g++ -std=c++23 -Wall -Wextra -Werror -Iinclude examples/host.cpp -Lbuild/debug -luniversal_system_registry -luniversal_registry -luniversal_runtime -luniversal_core -pthread -o build/debug/host
./build/debug/host
```

For OFF replace each `build/debug` with `build/doc001-off`. For Release use `build/release`
and replace MSVC `/MDd` with `/MD`. Expect exit 0 and one line.

```text
permission_denied ambiguous partial 2 unavailable
```

1. The host transfers exclusive registry ownership into a fixed runtime. It uses its borrow
   only after successful startup. For a smaller lifecycle see [embedded and waiting](../architecture/runtime.md#host-examples).
2. The guest has no grants. Only the host's live reader may inspect, activate and invoke
   the two fixtures. This policy assumes a fixed synthetic composition. Never extend it to
   other providers without reviewing permissions, effects and identity binding.
3. Full scope visibility reveals two matches. Exact selection chooses one. A successful outer
   result retains two logical CPUs, an absent OS version and a failed hostname section.
   The reader lacks code disclosure, so the projected failure is `unavailable`.
4. The driver requests stop and checks completion before releasing the runtime.
   Exit codes 1 and 2 mean composition failed, 3 startup, 4 shutdown and 5 a result mismatch.
   Inspect the failed Result in trusted code. Keep diagnostics private. Host-side allocations
   during setup can throw. The example assumes sufficient memory.

## Reuse the targets

For an existing CMake consumer that adds this checkout via `add_subdirectory`, use
`target_link_libraries(my_target PRIVATE Universal::SystemRegistry)` for the portable host.
It brings Registry, Runtime, threading and Core. Link only `Universal::Runtime` for lifecycle,
`Universal::Registry` for generic operations or `Universal::Core` for portable values.
Use C++23. Add `Universal::SystemNative` only when that target exists and native reads
are authorized. These are build-tree snippets. No installed package is provided.

The three architecture C++ blocks are compile-only functions. Save one verbatim as
`build/sample.cpp` and compile with `cl /std:c++latest /EHsc /Iinclude /c build/sample.cpp /Fobuild/sample.obj`
or `g++ -std=c++23 -Iinclude -c build/sample.cpp -o build/sample.o`. Expect an object file.
The [standalone factory](../architecture/system-provider.md#native-build-and-usage) and
[registry sample](../architecture/registry.md#host-example) need native linkage when used.
They propagate errors. Never print raw native details. The waiting example needs a separate
stop requester. Join all users before destruction.

## Explore tested variations

Run `ctest --preset debug -R "system_provider|registry_composition|registry_system|runtime_lifecycle"`.
Expect four passes. Follow [simulated standalone reads](../../tests/system_provider_test.cpp),
[custom Sample and Counter](../../tests/registry/check.hpp),
[multiple instances and incompatible types](../../tests/registry/composition.cpp) and
[aggregate denial](../../tests/registry/system.cpp). Test-only policies are fixtures.
For authorized native AUTO use `ctest --preset debug -R "registry_native|system_native_integration"`.
Both require working local sources. See [verification](../evidence/local.md) and
[recovery](troubleshooting.md).
