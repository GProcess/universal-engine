# Task 086.3 — Build, Test, Benchmark and Tooling Refactoring

Status: refactoring candidate; complete project qualification pending.
Exact base `bbc3148ceb4d6334747dfd05577e6a00590fbb3d`, tree `3dbec6623d6a9a550d45da367814f7c45c691ccf`.
[Approved plan](m08-task-plan.md#approved-v1-quality-amendment),
[findings ledger](086-1-codebase-repository-audit.md),
[086.2 closure](https://github.com/GProcess/universal-engine/pull/86#issuecomment-8037899386). The corrected 086.2 qualification and independent
artifact audit are retained as historical evidence, not fresh 086.3 results.
No open predecessor gate. Parent 086/G06 remain open; no release or
branch deletion authorized.

## Changes and exact source controls

F004: split root registration at existing complete top-level blocks with
same-directory include(), retaining command order, scope, source/binary
paths, platform conditions, fixture discovery, app, Threads and install
entry ordering. No add_subdirectory or new target. Expanding the five
new includes in their original positions reconstructs the exact original
root CMakeLists.txt text (verified by equality), before any later edits.
No direct CMAKE_CURRENT_LIST_FILE/DIR or CMAKE_PARENT_LIST_FILE use in
extracted blocks. Root lines 2695 to 113;
source declaration token counts are unchanged: {"add_executable":138,"add_custom_target":54,"add_test":70,"ue_enable_warnings":107,"INTERPROCEDURAL_OPTIMIZATION":37,"target_compile_definitions":60,"target_compile_options":4,"target_link_libraries":110,"set_tests_properties":10}.
These counts apply to the pure relocation before the narrow helper extraction.
They are lexical controls, not actual full configured build graph proof.

| Original root lines | New private module |
| --- | --- |
| 60–126 | `cmake/CoreTargets.cmake` |
| 128–254 | `cmake/NativeTests.cmake` |
| 256–639 | `cmake/NativeBenchmarks.cmake` |
| 661–1785 | `cmake/Benchmarks.cmake` |
| 1787–2670 | `cmake/Tests.cmake` |

Within Benchmarks.cmake, the three control, sequence and composition
core-only timing/allocation registration blocks were identical under
explicit stem/macro substitution (81 original lines). Use one narrow
function with explicit source lists and allocation definition; retain six
executables, six run targets, core-only link, IPO-off properties, warning
flags, independent timing/allocation sources and target names. All 50
benchmark_name references in the original module are local to the
corresponding loop (assignment/use); no external consumer identified.
The three simple core-only SDK consumer test registrations (12 lines)
share one narrow test function. Exact source reconstruction verified
for both modules by replacing the calls with the original blocks and
removing the function definitions. No expansion of fixture-specific or
platform-specific targets merely to reduce duplication.

F005: compare all 52 test translation units named by the original root
CMake. 48 have the identical Check body, apart from optional blank line;
extract those into private inline tests/Check.hpp. Exact reconstruction
of each original source after removing the include and replacing the
using-declaration with its original body verified. 1,379 lexical Check
call sites preserved across those 48 units; no assertion or caller
edited. DynamicFoundationTests, ExecutionInteractionTests,
RemoteTlsTests and VersionTests have no matching helper and are
unchanged. No installed or production header added. Distinct test
entry points, diagnostics and failure return values preserved.

F006: Control and Sequence harnesses had exactly identical Require and
Measure bodies after substituting their respective allocation macro.
Share the private implementation, retaining seven samples, 128 iterations,
steady clock, warmup, median, nonzero balanced allocations, output labels
and separate binaries. Both main bodies are byte-identical to base,
including independent 32-byte positive instrumentation controls and
workloads. Composition differs in count/output and zero-allocation
acceptance (including zero allocations for a structural reference).
Keep Composition's separate harness and explicit validation-call oracle;
no change to its source. Actual workload timing/allocation results pending.

F011: remove exactly the second Threads discovery from the independent
SDK consumer; first REQUIRED discovery and every target/link/flag remain.
No new installed file, package membership or supported public API claim.
Professional public-only onboarding remains Task 089.

F014: document the feasibility probe exit semantics directly in its source;
no change to its behavior, ignore rules or mandatory native enforcement
oracles. Retain diagnostic role. Exact staged tree before updating
this decision/ledger: 523 tracked regular mode-100644 blobs, no
case-fold path collision, symlink, executable mode, submodule or
matching generated/build/archive/log/temp/backup path. Tree traversal
not truncated. This is tracked-path hygiene, not a local untracked-file
or full semantic dead-code proof. Presets and ignore rules retained.

## Independent focused qualification

Actual Linux x64 GCC 14.2.0, C++23, -O2 -Wall -Wextra -Wpedantic
-Werror. The private Check.hpp blob
1a6e49cb52510128536d696f8730f0eff79ba2d1 was independently
reconstructed and verified with git hash-object. A standalone positive
control exited zero with no output; a negative control exited one with
exact stderr "Failed: negative control" and newline, no stdout.
Temporary probe SHA-256
98ad2cf58812d9cb118926bc4640f01b45bc139fb0bfda9c98eb76538257058b.

Actual standalone synthetic workload against exact verified shared
harness blob 18b42ecb27eda722d81b6908a1308094baf45367 and unchanged
AllocationTracking.hpp/cpp blobs e5f5238f0b0b7a9ffd2f5fc6cf61bc3187c1de47
and 8c000c2242a07dca676f357ab0669fb6bbed782b. Same compiler/flags.
Three configurations compiled and ran: timing observed 897 calls
(one warmup plus 7*128), median output and exact warmup/timing
failure messages; both distinct allocation defines each observed
two calls, one measured 32-byte allocation and matching free, refused
zero allocation and failed measured work and warmup. All exit zero.
Temporary probe SHA-256
6be95c7617d6ee80267ab4a7b0bf6a709ef7edbfbd1093c8e8a0cf911459714d.
Synthetic workload controls only, not performance or actual product
workload evidence. Do not compare the synthetic elapsed time to baseline.

Actual CMake 3.31.6, Ninja, GCC 14.2.0 independent focused configure
probe: reproduced the three original registration blocks and exact new
helper declarations/calls in a temporary project using placeholder
translation units and the original warning configuration. Compared
CMake File API codemodel target names/types/sources/compile groups,
link/archive fragments and dependencies/artifacts, compile_commands,
CTest JSON and Ninja target help. Normalize build paths and exclude
backtrace metadata only (initial difference identified language-standard
backtrace IDs from the new function location; standard remained 23).
Global Release IPO enabled to exercise explicit pair disabling. Five
before/after pairs equal:

| Config | Benchmarks | Testing | Targets including CTest utilities | Compile commands | CTest cases |
| --- | --- | --- | ---: | ---: | ---: |
| Debug | ON | ON | 44 | 19 | 3 |
| Release | ON | ON | 44 | 19 | 3 |
| Release | ON | OFF | 13 | 16 | 0 |
| Release | OFF | ON | 32 | 4 | 3 |
| Release | OFF | OFF | 1 | 1 | 0 |

Temporary probe SHA-256
a71930b08ec26b081b450184466170b92c57187fd56e6e73f97f69081b9d45f8.
This verifies configured behavior of the extracted registration
patterns in isolation, not the actual complete product graph. Package
audit script reads root CMake only for the unchanged project version;
no root registration parsing dependency identified in the inspected
preflight, inventory, impact, package and qualification scripts.

## Pending qualification and continuation

Source equivalence and focused controls above are actual results.
No complete local source checkout (network access unavailable in the
local execution environment), exact reference formatter, full configured
before/after target/flag/CTest inventory, full native tests or candidate
archive claim. Obtain actual configured inventories for supported options;
preserve independent packaging manifest and test oracles. Run applicable full
remote matrix, compare target/flag/CTest inventories, all affected
benchmark workloads and allocation controls, independent extracted SDK,
actual five original outer and eleven inner archives (expected unchanged
5/224/295 normal and 224 library-only file counts), protected integration
and exact-main qualification under active workflow. Do not start 086.4
until 086.3 closure; F001 branch remains untouched, F007/F008 and other
remaining findings retain their approved owner. No change in version,
public interfaces, product dependencies or protection settings.
