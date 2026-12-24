# Task 088.4 — Distribution provenance and reproducibility

[Approved scope](m08-task-plan.md) · [Inventory and findings](088-1-distribution-inventory.md) ·
[Installation](088-2-installation-compatibility.md) · [Supply chain](088-3-supply-chain.md)

## Which bytes were checked

The two independent hosted builds below used tree
`018966a2854abd4880edf48a6b4610f2528541c5` and clean configure-time
snapshots of 0.6.0. Their commit identities differ. The exact workflow
runs, original artifact IDs and SHA-256 values for each outer ZIP and
inner archive are in the linked receipts.

| Input | Revision | Receipt |
| --- | --- | --- |
| Tested merge of PR 94 | `a4479785a4e90ac7253943b0a2cf6200cd85efd4` | [Pre-integration audit](https://github.com/GProcess/universal-engine/pull/94#issuecomment-8048194678) |
| Protected main | `d79ebb5f9acdc6b710aebe48ea18bf67da44e73a` | [Post-integration audit](https://github.com/GProcess/universal-engine/pull/94#issuecomment-8048600902) |

Keep the PR head `9232328c19245c6f35d181978387cce421534bad` separate
from the actual tested merge. Both descend from
`63673faee4565290e1e84631835a3b786d177132` as recorded in the PR.
The [088.3 SPDX inventory](088-3-550e48a85102.spdx.json) retains its own
earlier inputs. Neither build above was published as a release.

## Build and verification procedure

1. Select the exact revision in a fresh checkout. Verify tracked content,
   subdirectories, clean state and the expected commit before configuration.
   Preserve the [configure-time metadata](../../cmake/Distribution.cmake)
   and the job logs. A clean snapshot alone cannot establish what happened
   later in a build.
2. Follow the pinned [distribution workflow](../../.github/workflows/distribution.yml)
   for each x64 Release build. Use C++23, Ninja, a static core, the
   selected compiler, application, remote interaction, tests and warnings
   as errors. Build, run the full CMake qualification and build
   `ue_package`. For GCC and MSVC also follow the
   [qualification workflow](../../.github/workflows/qualification.yml)
   with the `qualification-library-only` preset and remote interaction off.
   Keep the library-only output separate even when filenames coincide.
3. Match workflow event, run, attempt, successful job and provider digest
   to the original bytes. Use the [provider receipt](../../.github/scripts/provider_receipt.py),
   [manifest builder](../../.github/scripts/build_audit_manifest.py) and
   [archive auditor](../../.github/scripts/audit_distributions.py) with
   independently established references. Never derive expected source
   content or trusted generated files from the sample being judged.
4. Reconcile [install rules](../../cmake/Install.cmake), [package lists](../../cmake/Package.cmake)
   and the tracked tree. Check paths, types, duplicates, modes, CRC,
   sidecars, extracted file inventories, profile parity, portable source
   blobs, four generated CMake files per SDK and exact build metadata.
   Retain raw digests before diagnosing differences. Distinguish toolchain,
   platform, role and configuration in every comparison.

| Hosted environment | C++ compiler | CMake | System in build metadata |
| --- | --- | --- | --- |
| ubuntu-24.04 image 20261129.29.1 | GNU 14.2.0 or Clang 19.1.1 | 3.31.6 | 7.0.0-1020-azure except the normal main GCC job on 7.0.0-1018-aws |
| windows-2025-vs2026 image 20261213.340.1 | MSVC 19.52.37032.0 | 4.5.0 | 10.0.26100 |

Linux distribution logs report Ninja 1.13.2. The Windows image
inventory lists Ninja 1.13.2. See the receipts for the actual OpenSSL
package changes and DLL observations. Hosted images and package archives
can change. Record their identities again on subsequent builds.

## Like-for-like byte comparisons

All five artifact pairs retained the same paths and portable files.
Each side covers three Runtime, five SDK and three Complete archives.
The source revision in build-info.txt differs by design. Compression,
member dates and metadata are part of archive identity. Compare original
archives using their individual digests.

| Compiler and role | Bytes | Changed bytes | PR SHA-256 | Main SHA-256 |
| --- | ---: | ---: | --- | --- |
| Clang CLI | 24784 | 0 | `e373f2dd3bdf40cc5a25b8b5017f69d42033c8a6d3f52e4154e310fb03c5b37b` | Same |
| Clang library | 12360 | 0 | `f29362a65b9f839c06dff10a43eb9dd34303582f190e6c497a7529f985a0c5c4` | Same |
| GCC CLI | 30288 | 0 | `0a3680d0fd3d0f2a87a6a82680051cecc8cf2686773f7c0c2610fdb2d3a524f8` | Same |
| GCC library | 16832 | 0 | `f7350bdecb4872e35185e60f808b4416efb1fc86d61042fcd2c402c96682ca8b` | Same |
| GCC library-only library | 16832 | 0 | `f7350bdecb4872e35185e60f808b4416efb1fc86d61042fcd2c402c96682ca8b` | Same |
| MSVC CLI | 45568 | 4 | `59a8007b489d4833a2655d3d087340787b330649ae6ac2c64551f9992cd8c689` | `1cb0dd30c342b867898dedb07cf4d63d8ba1277d40ddb141a8111c73dea02a44` |
| MSVC library | 271014 | 30 | `cf18a759dd90fc3670ee7fae94dcc8ff684743c07510055d89e30bb5f7fb25bb` | `d84d129ecc637b95753f7865cc6d46c21b65dd74b4db39bce9ab8c48a1d6c9b1` |
| MSVC library-only library | 271014 | 29 | `f6ad5c582c04436f12153ee3c2faf9f9a99de8d0789489db7d4cb460410e53de` | `381b63f7d1d33013cf496029b1539a4b165b98c01b2b81695d15107e04108aee` |

**088.1-F03.** For the PE executable, read the COFF header and map the
debug directory RVA through the section table. The two four-byte
timestamps start at file offsets 256 and 31220. For each static library,
walk the archive with even padding. Inspect all seven member dates and
the four embedded COFF object timestamps. Comparing copies with only
those fields excluded leaves zero byte differences within each matched
role. Retain the unequal original Windows hashes.

Each MSVC library also contains four absolute hosted object paths in
`.debug$S`. These identify public build inputs on the hosted runner.
Comparing normal against library-only changes the build directory and
configuration together. Per object, 11 bytes in `.debug$S` and eight in
`.chks64` differ between roles beyond timestamps. Do not attribute the
checksum differences to a single input or claim Windows path independence.
Use clean public build roots for distributed files. Inspect paths again
at RC and final gates and block any artifact carrying private paths.
No binary rewriting, compiler flag change or claim of deterministic MSVC
output is justified by these samples.

## Controlled change of build root

A separate Linux x86-64 experiment held compiler, inputs, flags and
environment fixed while changing only the absolute working directory.
One root was longer and included spaces. Verify the six source inputs
and 98 installed headers against the tested tree. Use Debian g++-14
14.2.0-19 and GNU binutils 2.44 with only `PATH=/usr/bin:/bin`,
`LC_ALL=C` and `TZ=UTC` in the environment.

- Compile with `-std=c++23 -Wall -Wextra -Wpedantic -Werror -O3 -DNDEBUG -fno-lto`
  and the absolute include directory. Add the absolute src directory and
  define UE_VERSION_MAJOR, UE_VERSION_MINOR and UE_VERSION_PATCH as 0, 6
  and 0 respectively for the core.
- Compile src/Version.cpp, src/foundation/Error.cpp, src/behavior/ReadUpTo.cpp
  and src/authority/FileReadAccess.cpp in that order, including the private
  ReadUpTo.hpp dependency. Use each basename with an appended .o.
  Run `ar qc libue_core.a` with those four objects, then `ranlib libue_core.a`.
- Compile app/Main.cpp separately. Link Main.cpp.o followed by libue_core.a
  with g++-14, `-O3 -DNDEBUG -fno-lto`. Run each local executable with
  `--version` and compare every output byte.

Both executions printed `Universal Engine 0.6.0` followed by LF.
All five objects, the library and executable matched across roots.
No temporary root string was found in the seven outputs.

| Output | Bytes | SHA-256 in both roots |
| --- | ---: | --- |
| libue_core.a | 15968 | 9c1d7acdaa783df5a51cd7ba647ece1dcf6de33d90cbca1363bb916526bfe496 |
| universal-engine | 30520 | 4dd4892cf45e28d0615ec779b31c38bc9c95114c596ed2dc33e2294719bcb1be |

This was a direct compiler experiment on the core and CLI. It did
not rebuild the hosted CMake packages or execute downloaded binaries.
Its hashes differ from the hosted GCC outputs. The evidence supports a
repeatable procedure and the specific byte comparisons above.

## Remaining gates

The reviewed hosted paths resolve F03 for these inputs with a documented
limitation. Preserve 088.1-F01 and F02 for 089.1–089.4. Recheck links,
examples, duplicates, package membership and the independent SDK journey.
Any packaging change requires full qualification. Refresh dependency,
license, vulnerability, SBOM, provenance and archive evidence for the
actual RC and final revisions. Publication requires separate approval.
