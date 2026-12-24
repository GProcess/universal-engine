# Distribution Compatibility

## 1. Distribution Profiles

Universal Engine provides three initial distribution profiles.

| Profile | Purpose |
| --- | --- |
| Runtime | Standalone application usage |
| SDK | Native C++ application integration |
| Complete | Runtime, SDK and architectural documentation |

All profiles originate from the same implementation.

The SDK does not require the standalone application.

### Documentation layout

All profiles use the canonical `docs/` hierarchy under the installation
data directory (normally `share/UniversalEngine`). Start with:

| Profile | Entry point under `docs/` |
| --- | --- |
| Runtime | `user-guide.md` |
| SDK | `sdk-integration.md` |
| Complete | Both entry points and the long-term vision |

This compatibility document is shared by every profile. SDK includes the
linked technical references and historical context so that its relative
navigation does not require Internet access. References explicitly marked
as repository material are online; historical qualification observations
apply to the recorded revisions, not to all distributions.

The earlier 0.6.0 archives used flat data-directory documentation names.
For this candidate, `usage.md` is replaced by `docs/user-guide.md`, and
`distribution-compatibility.md` and the former SDK Markdown files move
under `docs/`. Update documentation bookmarks or scripts that locate
those files. No old-path duplicate copies are installed. This changes
neither the executable location nor the native header, library, ABI or
CMake package paths.

## 2. Initial Distribution Targets

| System | Architecture | Toolchain | Archive |
| --- | --- | --- | --- |
| Windows | x64 | MSVC | ZIP |
| Linux | x64 | GCC | TAR.GZ |
| Linux | x64 | Clang | TAR.GZ |

Initial distribution archives use Release builds.

Debug installations remain available from compatible
local builds.

Additional environments require separate qualification.

## 3. Runtime Requirements

The application requires a compatible operating system,
processor architecture and native runtime environment.

The initial distributions do not bundle operating system
libraries or compiler runtime redistributables.

### Windows

Applications linked against the shared MSVC runtime
require a compatible Microsoft Visual C++ Redistributable.

The redistributable must support the target architecture
and the toolchain used to produce the application.

See:

https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist/

### Linux

Applications require compatible versions of their native
shared libraries.

These may include the C runtime, C++ standard library
and compiler support libraries.

Compatibility across Linux distributions must not be
assumed solely from the executable architecture.

The initial qualification environments do not establish
a universal minimum Linux runtime version.

### Observed Local Release Dependencies

The initial Windows MSVC Release executable directly
imports the following runtime libraries:

- MSVCP140.dll
- VCRUNTIME140.dll
- VCRUNTIME140_1.dll
- Universal CRT API-set libraries
- KERNEL32.dll

The initial GCC and Clang Release executables were
inspected on Fedora Linux 44 under WSL2.

Their resolved native dependencies include:

- libstdc++.so.6
- libgcc_s.so.1
- libc.so.6
- libm.so.6
- The native ELF dynamic loader
- The Linux virtual dynamic shared object

Both qualified local Linux compiler configurations
use libstdc++ as their C++ standard library.

The highest observed required symbol versions are:

| Symbol family | GCC Release | Clang Release |
| --- | --- | --- |
| GLIBC | 2.34 | 2.34 |
| GLIBCXX | 3.4.26 | 3.4.26 |
| CXXABI | 1.3.9 | 1.3.9 |
| GCC | 3.0 | 3.0 |

These observations apply to the inspected local
executables only.

They do not establish the minimum supported operating
system version, the complete transitive dependency
requirements or compatibility of independently produced
distribution artifacts.

## 4. SDK Compatibility

The native C++ SDK requires compatibility between the
library producer and the consuming application.

Relevant compatibility dimensions include:

- Operating system.
- Processor architecture.
- Compiler and linker.
- C++ standard library.
- Native runtime libraries.
- Build configuration.
- ABI-affecting compilation options.
- Public interface version.

The CMake package uses ExactVersion compatibility.

Version matching alone does not establish ABI
compatibility.

Debug and Release libraries must not be assumed
interchangeable.

Different compiler families must not be assumed
interchangeable.

Rebuild Universal Engine from source when the provided
binary SDK is incompatible with the consumer environment.

## 5. Installation and Relocation

Distribution archives can be extracted into an appropriate
local directory.

The SDK uses relative installation relationships and
relocatable CMake package configuration.

Preserve the extracted directory structure.

Relocation does not imply compatibility across different
operating environments.

## 6. Build Metadata

Each profile includes build-info.txt.

This file identifies the engine version, source revision
when available, source state, target environment, compiler,
compiler version and build configuration.

Source metadata represents a configure-time snapshot.

A dirty source state indicates that the recorded Git
revision does not uniquely identify the actual source
contents.

An unknown source state indicates that the corresponding
Git information was unavailable.

These metadata are descriptive build information, not
cryptographically authenticated provenance attestations.

## 7. Archive Integrity

Each archive is accompanied by a SHA-256 checksum file.

To calculate an archive digest using CMake:

```shell
cmake -E sha256sum archive-name
```

Compare the resulting digest with the expected checksum
obtained through a trusted distribution channel.

Checksum equality supports archive integrity verification.

It does not independently establish publisher identity
or protect against replacement of both the archive and
its accompanying checksum.

Digital signatures and authenticated provenance remain
subject to subsequent qualification.

## 8. License

All initial distribution profiles include the
Apache License, Version 2.0.

External runtime components remain subject to their
respective licenses and redistribution conditions.

## 9. Qualification Boundaries

Distribution qualification establishes representative
operation within the tested environments.

It does not establish:

- Universal binary compatibility.
- Complete runtime dependency independence.
- Compatibility with every operating system version.
- Reproducible binary generation.
- Cryptographically authenticated provenance.
- Compatibility with arbitrary custom compiler options.

Additional guarantees require explicit implementation
and qualification evidence.
