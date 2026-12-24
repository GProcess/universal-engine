# Task 086.3 — Build, Test, Benchmark and Tooling Refactoring

Status: initial candidate; qualification and remaining finding review pending.
Exact base `bbc3148ceb4d6334747dfd05577e6a00590fbb3d`, tree `3dbec6623d6a9a550d45da367814f7c45c691ccf`.
[Approved plan](m08-task-plan.md#approved-v1-quality-amendment),
[findings ledger](086-1-codebase-repository-audit.md),
[086.2 closure](https://github.com/GProcess/universal-engine/pull/86#issuecomment-8037899386). The corrected 086.2 qualification and independent
artifact audit are retained as historical evidence, not fresh 086.3 results.
No open predecessor gate. Parent 086/G06 remain open; no release or
branch deletion authorized.

## Initial changes and exact source controls

F004: split root registration at existing complete top-level blocks with
same-directory include(), retaining command order, scope, source/binary
paths, platform conditions, fixture discovery, app, Threads and install
entry ordering. No add_subdirectory or new target. Expanding the five
new includes in their original positions reconstructs the exact original
root CMakeLists.txt text (verified by equality), before any later edits.
No direct CMAKE_CURRENT_LIST_FILE/DIR or CMAKE_PARENT_LIST_FILE use in
extracted blocks. Root lines 2695 to 113;
source declaration token counts are unchanged: {"add_executable":138,"add_custom_target":54,"add_test":70,"ue_enable_warnings":107,"INTERPROCEDURAL_OPTIMIZATION":37,"target_compile_definitions":60,"target_compile_options":4,"target_link_libraries":110,"set_tests_properties":10}.
These are lexical controls, not actual configured build graph proof.

| Original root lines | New private module |
| --- | --- |
| 60–126 | `cmake/CoreTargets.cmake` |
| 128–254 | `cmake/NativeTests.cmake` |
| 256–639 | `cmake/NativeBenchmarks.cmake` |
| 661–1785 | `cmake/Benchmarks.cmake` |
| 1787–2670 | `cmake/Tests.cmake` |

F005: initial three independently identified identical Check bodies in
ArgumentValidationTests, ProtectedInvocationTests and ResourceTests now
use a private inline Check helper. Exact source reconstruction and
unchanged call-site counts (29, 28, 27 respectively)
verified; existing failure text, return value and branch logic unchanged.
Remaining test helpers must be compared before final disposition; no
assumption that all 48 signatures have equal behavior. Verify diagnostic
negative control and each affected test. No production or installed SDK
header added.

F006: Control and Sequence harnesses had exactly identical Require and
Measure bodies after substituting their respective allocation macro.
Share the private implementation, retaining seven samples, 128 iterations,
steady clock, warmup, median, nonzero balanced allocations, output labels
and separate binaries. Both main bodies are byte-identical to base,
including independent 32-byte positive instrumentation controls and
workloads. Composition differs in count/output and zero-allocation
acceptance; retain it pending explicit further comparison rather than
silently sharing its oracle. Actual timing/allocation results pending.

F011: remove exactly the second Threads discovery from the independent
SDK consumer; first REQUIRED discovery and every target/link/flag remain.
No new installed file, package membership or supported public API claim.
Professional public-only onboarding remains Task 089.

F014: document the feasibility probe exit semantics directly in its source;
no change to its behavior, ignore rules or mandatory native enforcement
oracles. Retain diagnostic role; final repository hygiene screen pending.

## Pending qualification and continuation

Initial connector-only source equality checks above are actual checks.
No local source checkout, exact reference formatter, actual configured
before/after target/flag/CTest inventory, native test, timing, allocation
or candidate archive claim. Review remaining helper and build repetition
and actual configured inventories for all supported options; preserve
independent packaging manifest and test oracles. Run applicable full
remote matrix, compare target/flag/CTest inventories, all affected
benchmark workloads and allocation controls, independent extracted SDK,
actual five original outer and eleven inner archives (expected unchanged
5/224/295 normal and 224 library-only file counts), protected integration
and exact-main qualification under active workflow. Do not start 086.4
until 086.3 closure; F001 branch remains untouched, F007/F008 and other
remaining findings retain their approved owner. No change in version,
public interfaces, product dependencies or protection settings.
