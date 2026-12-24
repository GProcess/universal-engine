# Task 088.2 — Clean installation and compatibility

## Evidence boundary

[Approved M08 plan](m08-task-plan.md) · [Inventory](088-1-distribution-inventory.md) ·
[Original main receipts and hashes](https://github.com/GProcess/universal-engine/pull/91#issuecomment-8047205781)

The inventory integration at `d894808596b156a9ab32e2311aff2e2e409bb765`
changed three operational Markdown files and existing roadmap text.
The original distributions still identify their actual source revision
`550e48a85102490ced36545cbbd24dfa02c09b80`. The binaries, CMake files,
headers, examples, install rules, toolchains and test inputs of the
observed runs are unchanged by this documentation increment. Retain the
actual native observations. Repackage the updated Complete documentation
at the next full gate.

Clean here means fresh hosted Windows and Linux jobs, empty staging,
extraction and consumer directories, and explicit package lookup.
The runners include development tools and native prerequisites. These
tests do not establish operation on a bare OS, a different runtime ABI
or every user installation. No system-wide installation is required.

## Observed Release x64 matrix

| Hosted environment | Compiler / CMake | Distribution job | Additional library-only SDK job |
| --- | --- | --- | --- |
| Ubuntu 24.04 | GCC 14.2.0 / 3.31.6 | [159717997447](https://github.com/GProcess/universal-engine/actions/runs/51669464960/job/159717997447) | [159718001662](https://github.com/GProcess/universal-engine/actions/runs/51669464877/job/159718001662) |
| Ubuntu 24.04 | Clang 19.1.1 / 3.31.6 | [159717997496](https://github.com/GProcess/universal-engine/actions/runs/51669464960/job/159717997496) | No separate archive |
| Windows Server 2025 | MSVC 19.52.37032.0 / 4.5.0 | [159717997462](https://github.com/GProcess/universal-engine/actions/runs/51669464960/job/159717997462) | [159718001552](https://github.com/GProcess/universal-engine/actions/runs/51669464877/job/159718001552) |

1. [Packaging](../../cmake/Package.cmake) creates fresh component
   prefixes, checks the staged inventory, repacks and extracts, verifies
   the sidecar, compares every extracted file with staging and runs
   probes from a separate working directory. Each normal job logged
   identity, help, version and binary read success in Runtime and
   Complete, for 24 scenario passes across six extracted applications.
2. [SDK tests](../../tests/SdkTests.cmake) install Common and SDK,
   move the directory, require the old path to be absent and reject
   symlinks. The installed CTest passed in each of the three normal
   distribution jobs. Archive mode uses a separate extracted prefix.
3. For each of eight extracted SDKs, the installed example sources
   were copied to a fresh independent project. The harness adds
   disposable private header checks there. The [consumer](../../examples/sdk-consumer/CMakeLists.txt)
   uses an explicit config directory with NO_DEFAULT_PATH, rejects
   999.0.0 EXACT, requires 0.6.0 EXACT and checks the resolved config
   path. Version validation and archive consumption passed eight times.
   The compiled consumer must return zero, print Universal Engine 0.6.0
   followed by a newline and produce no diagnostics. The separate
   documentation-only developer journey remains due in 089.
4. The tested remote examples found OpenSSL 3.0.13 on Linux and
   3.6.5 on Windows. The [component map](088-1-distribution-inventory.md#dependencies-and-license-boundary)
   separates core, loader and optional remote requirements. Consumers
   need compatible native runtimes and C++ ABI settings. No attempt was
   made to remove system runtimes from a host. Missing archive members,
   incompatible package versions and an incorrect discovery path are
   distinct from OS loader failures.

## Independent relocated GCC consumer

A separate Linux x64 environment used the original normal SDK
(17802685970) and library-only SDK (17803050590). In each disposable
224-file copy, verify installed headers against the pinned source
and the static library against SHA-256
`f7350bdecb4872e35185e60f808b4416efb1fc86d61042fcd2c402c96682ca8b`.
Move the staging directory to a distinct prefix containing a space
and confirm staging disappeared. Build in a third directory with
GCC 14.2.0, using only PATH, HOME and LANG in the process environment.

Use a minimal main including ue/Version.hpp. Call ue::GetVersion()
and return success only for Major 0, Minor 6 and Patch 0. The direct
invocation was `g++-14 -std=c++23 -Wall -Wextra -Wpedantic -Werror -O2 -I "$prefix/include" main.cpp "$prefix/lib/libue_core.a" -o smoke`.
No CMake, repository include directory, application executable, explicit
crypto or thread linkage was used in this supplemental probe.

| Control | Observed outcome |
| --- | --- |
| Build, link and execute against each moved prefix | 2/2 exited zero with empty output and diagnostics |
| Withhold lib/libue_core.a in one disposable copy at a time | 2/2 link failures naming the absent file, no executable |
| Restore library and withhold include/ue/Version.hpp | 2/2 compile failures naming the absent header, no executable |
| Remove the second prefix, rebuild and execute against the preserved first | Passed, then both disposable prefixes were absent |

The test exercises side-by-side replacement at the same version.
It does not demonstrate a cross-version upgrade or an MSVC rollback.

## Archive installation, replacement and removal

1. Match architecture, runtime, toolchain, configuration and exact SDK
   version. Verify the archive against the trusted digest before use.
   Keep the [runtime prerequisites](../../docs/distribution-compatibility.md#3-runtime-requirements)
   available. Extract into a fresh user-owned directory and preserve
   the internal layout.
2. Check the executable version for Runtime or Complete. For SDK use
   a fresh consumer build directory and set UniversalEngine_DIR to the
   extracted lib/cmake/UniversalEngine directory. Require the exact
   installed version and verify the resolved path, build and run.
3. For an update, stage alongside the previous version and validate
   before switching callers. Reconfigure and relink static consumers.
   Retain the prior prefix and application build for rollback. Never
   overlay incompatible profiles or merge shared system directories.
4. Stop affected programs, remove references to the retired prefix
   and verify no consumer still needs it. Remove only the dedicated
   archive directory after preserving user data. Leave separately
   managed runtimes and unrelated files in place.

088.3 owns dependency versions, SBOM, licensing, vulnerability review
and approved reporting policy. 088.4 owns provenance and controlled
reproducibility. Preserve all three 088.1 findings and the final V1 gates.
