# Distribution Compatibility

## 1. Distribution Profiles

Universal Engine provides three initial distribution profiles.

| Profile | Purpose |
| --- | --- |
| Runtime | Standalone CLI and, when enabled, the operational host |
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
In the 1.0.0 layout, `usage.md` is replaced by `docs/user-guide.md`, and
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

### Optional operational host

Host-enabled Runtime and Complete packages include a separate
`bin/universal-engine-host` executable (with `.exe` on Windows).
The private native loader uses Windows CNG or the glibc Linux dynamic
loader and OpenSSL Crypto. Install the matching system runtime libraries.
The parser is compiled into the host. Its MIT notice is installed at
`share/UniversalEngine/licenses/nlohmann-json-3.12.0.txt`.
The legacy executable never starts the host, and the SDK profile omits
the host, sample requests and host-only dependency notice.
Qualified Complete builds additionally carry a dormant capacity bundle
under `share/UniversalEngine/capacity/`. Its deployment requires separate
administrator approval. Preserve existing source-built Linux approvals
only for the matching original deployment. Never copy them into a
prebuilt deployment.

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

The CMake package uses numeric ExactVersion compatibility and strict
release identity selection. A prerelease requires explicit selection
of its full identity as described in the SDK integration guide
(online: https://github.com/GProcess/universal-engine/blob/main/docs/sdk-integration.md).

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

This file identifies the complete engine release identity, source revision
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

## 10. Upgrade, removal and support

The archives are relocatable files, not a system installer. For an
upgrade, extract the new archive into a separate dedicated prefix,
verify its checksum and build metadata, and repeat the applicable
CLI or SDK getting-started checks. Do not overlay a new SDK on an
older SDK: stale headers or generated CMake targets may otherwise
survive. Reconfigure consumers in fresh build directories against the
exact selected SDK version, compatible toolchain and configuration.
Rebuild dependent native consumers; use the documented interface and
protocol negotiation for extensions and peers. A prior successful
build or matching product major version is not a binary-compatibility
receipt.

For rollback, retain the previous compatible prefix and the matching
consumer build until the new selection is verified. Keep separately owned
private operator state outside the installation. Stop and observe actual
owner termination before switching; an acknowledgement alone is not
termination. Explicitly registered services require separate supervisor
stop and removal of the owned registration. Renew deployment approval for
the selected executable and its dependencies. Checkpoint support is a
feature and format compatibility question, not a consequence of matching
version strings. Do not pass an unsupported record to an older executable.
Inspect retained state with a compatible host and resume only a separately
confirmed generation; no grants, sessions or uncertain remote effects are
restored.

For removal, stop
programs using the selected installation and remove only the files
owned by that installation. A dedicated archive extraction directory
may be removed after preserving any user files placed there. For an
installation into a shared prefix, use the actual installation file
inventory to identify its owned paths; never remove the entire shared
prefix. Remove or update user-configured package search paths,
bookmarks and shortcuts that refer to the removed installation.
Universal Engine does not supply an automatic migration or system
uninstaller for these archive profiles.

The latest stable release and current main are the scope of the
[repository security policy (online)](https://github.com/GProcess/universal-engine/blob/main/SECURITY.md).
Reports for older releases are welcome when the issue may still
apply; fixes for older versions and response times are not guaranteed.
Use the private advisory channel for vulnerabilities. Keep OS,
compiler runtime and selected third-party dependencies maintained.
The [official release history (online)](https://github.com/GProcess/universal-engine/releases)
provides the release-specific notes and verified publication evidence.
The presence of a documentation update on main does not establish
a new published archive or a qualified release candidate.
