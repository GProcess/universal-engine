# Task 089.4 — Independent installed SDK journey

Status: partial independent developer-experience evidence; not closure.

## Inputs and provenance

Reviewed main 09dbb31709e25fd3783811d7714f0f83bf11ab64, tree be091fb1a8578c4a4caa9d8ee819fcd8c3d79ea3. The last full native main
qualification is d20b77f621eceddbb432624f3ae19ec254e7c537,
[PR 109 receipt](https://github.com/GProcess/universal-engine/pull/109#issuecomment-8067409555).
The actual Git comparison through reviewed main contains six
integrations and 62 Markdown paths (49 under docs), no source,
example, build, test, workflow or package membership changes.
The latest stable release is [v0.6.0](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0);
its publication is separate from main.

Downloaded original GCC artifact 17849869544, Distribution run
51790395802, independently rechecked provider SHA-256, ZIP CRC,
the three inner archive digests and their sidecars. No reconstructed
or relabeled original artifact:

| Input | SHA-256 |
| --- | --- |
| Outer ZIP | 05e5ee41ca05fe22ecf81d1512e7c5db17183cd507a19f45007898c03c81f60f |
| Runtime | 5bfe6a70a549d3c11244e4369c882088b9d4d863943320f9cb410493c8dbb59b |
| SDK | 0c37530bf487a2967a70b0784868a60d3723e1081a4f210b760b22e402cf65f5 |
| Complete | 07b575e21c6cd159340708ccd491e01bb329d3d2edf5c54e4e10157481fc070f |

All three build metadata files identify 0.6.0, exact PR 109 main,
clean configure-time snapshot, Linux x64, GCC 14.2.0, Release,
CMake 3.31.6, C++23, static library. The delivered SDK guide blob
ab0b6066f21d4a48d6ef3a914138bd874e405459 matches that Git revision.
Its two minimal project snippets (927 and 247 bytes) are identical to
reviewed main. The copied CMake consumer blob
7b80a3f50e3b5e348d3822835634e71b03c96301 matches current source.
The archive itself does not contain subsequent documentation changes.

## Independent execution

Fresh disposable Linux x86-64 Debian 13 environment, GNU C/C++
14.2.0, CMake 3.31.6, Ninja 1.12.1, Release, OpenSSL 3.5.7 when
selected. No engine repository checkout, private qualification
module or source-tree link used. Relocated SDK into a directory
with spaces. Copied delivered example directory to a writable
consumer source directory. Use the documented exact-version
and explicit configuration-directory arguments and separate build
directories for the minimal, default, C ABI, native loader,
external process and remote configurations.

The exact archived minimal CMakeLists.txt and Main.cpp compiled,
linked and ran (Universal Engine 0.6.0). A fresh configure for
999.0.0 failed with the actual designated config and version
0.6.0 in the diagnostic. The comprehensive example selected the
relocated config. The initial wider compile exceeded the tool
deadline; resuming the same independent build completed the
remaining selected targets without source changes.

| Scope | Actual result |
| --- | --- |
| Minimal external application | Passed, exact linked version |
| Default foundation and composition | ue-sdk-consumer, ue-composition-consumer, ue-sequence-consumer, ue-control-consumer, ue-recursive-consumer, ue-points-consumer passed |
| Extension-provided services | ue-deferred-consumer, ue-framed-consumer, ue-restrictive-consumer passed |
| Discovery, dependency planning and framing | ue-extension-discovery-consumer, ue-extension-dependencies-consumer, ue-boundary-frame-consumer passed; boundary mutation controls 8192 multi-byte cases (2399 accepted, 5793 rejected), 159488 protocol cases |
| Portable simulation | ue-isolation-consumer passed; not native containment |
| C ABI | UE_BUILD_ABI_EXAMPLE=ON; ue-abi-consumer and ue-abi-negotiation-consumer passed |
| Native loading lifecycle | UE_BUILD_NATIVE_LOADER_EXAMPLE=ON with C ABI enabled; ue-native-loader-consumer-run, ue-native-activation-consumer-run, ue-native-publication-consumer-run, ue-native-lifetime-consumer-run, ue-extension-loading-consumer-run, ue-native-replacement-consumer-run passed, including M05 and M07 integrated scenarios |
| External process | UE_BUILD_EXTERNAL_PROCESS_EXAMPLE=ON; ue-external-process-consumer-run, ue-local-transport-consumer-run, ue-external-session-consumer-run passed |
| Local instance | ue-local-instance-consumer-run passed 16 independent-process cases |
| Windows LPAC on Linux | ue-windows-job-consumer-run passed strict portable refusal, not Windows enforcement |
| Remote instance | UE_BUILD_REMOTE_EXAMPLE=ON; ue-remote-instance-consumer-run passed 22 independent-process cases, including IPv6 and integrated effects |
| Linux native isolation | ue-linux-native-consumer-run built; execution failed at preparation check line 184, bootstrap.environment.identity, Operation not permitted. This environment has effective UID zero; the profile requires a stable nonprivileged host. Do not alter host protections or claim native success. |
| Mediated native resource read | Build compiled its consumer object and fixtures before stopping on the Linux native failure. The run target was not executed; native preparation prerequisite remains unresolved here. |

Of the 29 guided example targets, 27 succeeded (including portable
Windows refusal), one failed and one was not executed. The separate
minimal application also succeeded. This is actual new execution
against previously qualified original bytes, not a fresh current-main
distribution or a replacement for the hosted native platform matrix.
The local and remote examples use independent fixture processes;
loopback does not establish WAN deployment performance.

Executed the original Runtime CLI: help and version worked,
a file with spaces in its name was read and compared byte for byte,
and a missing-file read returned exit 1, empty stdout and an error
diagnostic. No modification of an original archive.

## Installed navigation and maintenance

The actual extracted profiles contain 5/270/273 files and 2/68/70
Markdown documents for Runtime/SDK/Complete respectively.
All Markdown SHA-256 values within each profile are distinct.
Uncompressed Markdown totals 10290/978269/1000263 bytes.
Focused ordinary relative inline link path checks outside fenced
blocks: 1/569/575 occurrences, no missing path targets.
Fragment occurrences 0/6/6 were counted, not rendered. This
supports the 088.1-F01/F02 layout and obsolete-version dispositions
for the audited archive; final exact-current-document inventory,
rendering and installed journey are still required.

The candidate clarifies upgrade/removal and support for archive
installations and adds environment-specific troubleshooting to the
SDK guide. No new product files, native source, snippets, package
membership or dependencies. The release-specific notes must
distinguish the already published 0.6.0 composition release from
the later V1 stabilization, ABI/wire compatibility, packaging,
security, provenance and documentation work. The exact RC identity
and final release notes, asset manifest and publication remain
separate gates. The workflow changelog remains
[development/CHANGELOG.md](../CHANGELOG.md); release-specific
history is maintained in the official GitHub releases.

The earlier 089.1 Mermaid visual review remains open: no supported
renderer is available in this environment, and grammar checking is
not visual validation. Retain the independent semantic contract
review, remaining native Windows/Linux and current package evidence;
do not infer them from this successful subset. No release authorization.
