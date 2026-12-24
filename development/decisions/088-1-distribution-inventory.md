# Task 088.1 — Distribution cleanup and inventory

## Scope and evidence

[Approved M08 plan](m08-task-plan.md) · [SDK distribution](../../docs/sdk-distribution.md) ·
[Compatibility](../../docs/distribution-compatibility.md) ·
[Exact main archive and workflow receipt](https://github.com/GProcess/universal-engine/pull/91#issuecomment-8047205781)

Baseline `550e48a85102490ced36545cbbd24dfa02c09b80`,
tree `0037438a7c3cbc8d87db215a5bd2e1215892d1ed`, version 0.6.0.
Keep the existing membership. All regular files map to component rules.
No obsolete executable, private test module, build cache, CI workflow,
development ledger or unaccounted source file was found in the archives.
Three findings below require follow-up before V1. This record changes
no installed file list, target, version or release.

## What each package contains

Paths use the observed default layout. Data lives under
`share/UniversalEngine/`. Counts exclude directories and sidecars.

| Component | Regular files | Source and generated inputs |
| --- | ---: | --- |
| Common | 3 | Repository Apache-2.0 LICENSE, distribution-compatibility.md and generated build-info.txt |
| Runtime addition | 2 | Built bin/universal-engine (Windows .exe) and docs/initial-cli.md installed as usage.md |
| SDK addition | 221 | 98 public headers, 97 consumer files, 21 SDK documents, four generated CMake files and one built static library |
| Documentation addition | 69 | Every tracked Markdown file under docs/ at the baseline, retaining its path under the data directory |

| Archive | Components | Files | Source-backed | Generated text | Binaries |
| --- | --- | ---: | ---: | ---: | ---: |
| Runtime | Common + Runtime | 5 | 3 | 1 | 1 |
| SDK or library-only SDK | Common + SDK | 224 | 218 | 5 | 1 |
| Complete | Common + Runtime + SDK + Documentation | 295 | 288 | 5 | 2 |

The SDK consumer inventory includes 46 .cpp, 19 .hpp, four .c,
23 .cmake and five CMakeLists.txt files. All 97 tracked files under
examples/sdk-consumer/ match both install declarations and package
expectations. Platform fixtures are intentional sources for independent
builds. The private HeaderChecks.cmake module is added only to a
disposable consumer copy by [SDK tests](../../tests/SdkTests.cmake).

### Exact inventory reproduction

Use the full tracked file tree above and the common_files,
runtime_files and sdk_files declarations in [Package.cmake](../../cmake/Package.cmake).
Resolve the default bin, include, lib, lib/cmake/UniversalEngine and data
paths with the existing [manifest builder](../../.github/scripts/build_audit_manifest.py).
Use the prior qualified PR archive for each platform's generated CMake
reference. Assert exact membership with the [independent audit](../../.github/scripts/audit_distributions.py).
For each profile, sort relative regular-file paths lexicographically,
append one LF to each path, concatenate as UTF-8 and compute SHA-256.
These digests identify names only. The linked receipt separately records
all archive bytes and the original provider digests.

| Platform | Profile | Path list SHA-256 |
| --- | --- | --- |
| Linux | Runtime | `e02f9ab8edefc7e5eac582048f9ab0d46a7cee8984a2ec40a7349f5af7802650` |
| Linux | SDK | `8b19b475fa020ecab4a9572ad01cef6fbf670149ad57e62a7fc97ef7d556e7e1` |
| Linux | Complete | `bc51bde5c132cf17b85e665f1c003405d86791a9a8450530adc9bd6cabbcaded` |
| Windows | Runtime | `3946d3d6b42d406529a7c3997c563de59f247383a0b9a7ffba967c2cfdbca4a3` |
| Windows | SDK | `ff76cdf935393d60a503516d2a0bdee8b62681d2b3db000d2da517913683ea29` |
| Windows | Complete | `0b07d2af06cced6c4f26817290562d34f6e1fb8a1fb7568a55428d86dff636fa` |

### Packaging and relocation

[Install rules](../../cmake/Install.cmake) and [distribution metadata](../../cmake/Distribution.cmake)
supply the component inputs. The Release naming pattern is
`universal-engine-0.6.0-<system>-x64-<compiler>-release-<profile>.<format>`.
Observed tuples are windows/msvc/zip and linux/{gcc,clang}/tar.gz.
Each inner archive has a sibling .sha256 file. Normal workflows produce
all three profiles. GCC and MSVC library-only qualification each produce
an SDK with the same basename as its normal counterpart. Keep the
original artifact IDs separate to avoid overwriting one with the other.
Clang library-only is a build check without an extra distribution.

All five operations record clean configure-time source state, exact
revision, system and version, x64, compiler and version, CMake version,
Release, C++23 and static library type. Metadata is descriptive.
Installed configuration, exact version, targets and Release targets
are generated under lib/cmake/UniversalEngine. All inspected import
paths derive from the installed prefix, including the header directory
and lib/libue_core.a or lib/ue_core.lib. No runner prefix appeared in
generated CMake text. Preserve the relative layout when relocating.
The 088.2 gate covers actual consumption and refusal.

## Dependencies and license boundary

- [Core](../../cmake/CoreTargets.cmake) exports ue::core and C++23.
  The normal static archives each contain Version, Error, ReadUpTo
  and FileReadAccess objects (ar t). They ship no separate crypto,
  database, compiler runtime or package-manager payload.
- Direct executable imports (objdump -p) are libstdc++.so.6,
  libgcc_s.so.1 and libc.so.6 for GCC, plus libm.so.6 for Clang.
  MSVC directly imports MSVCP140, VCRUNTIME140, VCRUNTIME140_1,
  KERNEL32 and seven Universal CRT API sets. Treat these observations
  as specific to these builds. They exclude transitive runtime resolution.
- The [installed configuration](../../cmake/UniversalEngineConfig.cmake.in)
  requests OpenSSL 3.0 SSL and Crypto for the optional remote component
  on Windows or Linux, adding ws2_32 on Windows. The example links
  Threads separately. [Native loading](../../examples/sdk-consumer/NativeLoader.cmake)
  selects OpenSSL Crypto and dynamic loader support on Linux or bcrypt
  on Windows independently of remote interaction. See the
  [dependency map](082-architecture-minimality-audit.md) for platform
  isolation, local interaction and other selected example dependencies.
- Verified LICENSE against repository blob
  `d645695673349e3947e8e5ae42332d0ac3164cd7` in every profile.
  Third-party versions, obligations, notices, SBOM, security reporting
  and vulnerability dispositions remain mandatory in 088.3.

## Cleanup findings and required dispositions

| ID | Observation | Action and acceptance |
| --- | --- | --- |
| 088.1-F01 | Some repository-relative links fail after extraction. The two SDK integration examples still use 0.4.0 with exact version selection. | 089.1–089.4 must reconcile reader paths, label repository-only references, align examples with the tested package version and verify installed links and examples from clean prefixes. |
| 088.1-F02 | Each Complete archive has 23 identical documentation pairs totaling 222,357 redundant uncompressed bytes. | Preserve shared profile paths through this gate. In 089.1/089.4 evaluate one coherent documentation layout against standalone SDK/Runtime usability and Complete parity. Qualify any membership change fully. |
| 088.1-F03 | MSVC static libraries contain four absolute hosted build object paths each. Timestamp bytes also vary. | In 088.4 assess path disclosure and reproducibility on controlled inputs, including a different build root. Keep private workstation paths out of release artifacts. |

For F01, the repository [impact scanner](../../.github/scripts/impact.py)
prose and inline link grammar was applied to installed Markdown,
excluding external and fragment-only destinations. Resolve decoded
relative paths from the installed file's directory. Missing occurrences
over tested links were 12/12 for Runtime (usage.md), 20/78 for SDK
(19 in sdk-integration.md and one in abi-compatibility.md), and 62/473
for Complete. Complete includes the same 32 misses plus 30 references
from docs/ to repository-only content, including 17 from roadmap.md.
All missing destinations exist at the baseline source locations.
Counts describe this snapshot, exclude anchor and rendering checks and
must be refreshed after roadmap edits. Do not copy private development
material into packages to satisfy these links.

For F02, 21 SDK documents and distribution-compatibility.md account for
200,315 bytes. The additional usage.md and docs/initial-cli.md pair
accounts for 22,042 bytes. Dropping flat copies would break component
parity. Removing docs/ copies alone would break navigation there.

For F03, comparison with the corresponding PR builds found four changed
bytes in the Windows executable, confined to PE header and debug directory
timestamps at file offsets 256 and 31220. Each normal or library-only
MSVC library differed from its own PR counterpart in 36 bytes within
seven archive member dates and four COFF timestamps. The normal and
library-only build paths differ between roles. GCC and Clang binaries
matched their PR counterparts. The comparison used different revisions
with the same tree and does not establish reproducible release builds.

G08 remains open through 088.2–088.4. Reassess the exact final documentation,
membership, licenses and release artifacts in 089 and 090.
