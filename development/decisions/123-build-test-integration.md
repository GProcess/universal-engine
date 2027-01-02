# Task 123 — Build and test integration

[M12 plan](m12-task-plan.md) · [Task 122 closure](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304839203) · [Tool contract](../../docs/tool-integration.md)

The maintainer [approved](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303532029)
the following [A options](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303518234)
on 2027-01-02. Keep this adapter in optional Development. The
[direct-tool observations](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303556680)
guide fixture design. They do not qualify the adapter.

## Approved scope

- **BT-123-01 A.** Use typed, separately admitted configure, build and
  test requests over [PreparedTool and ToolRecovery](../../products/development/include/ue/development/Tool.hpp).
  Bind CMake, Ninja, CTest, the compiler and transitive helpers to trusted
  identities. Use single-config Debug or Release, explicit paths and
  finite parallelism. No ambient lookup or arbitrary command strings.
- **BT-123-02 A.** Require trusted local project scripts and dependencies,
  explicit clean staging and separate Source, Work and Output roots.
  No implicit download or shell through the adapter. Validate helper
  authority independently. Reject untrusted execution. Neither flags
  nor a trusted compiler establish isolation.
- **BT-123-03 A.** Preserve each stage's native outcome, stop cause,
  uncertainty and bounded diagnostics. Never retry a launch implicitly
  or advance on failure or uncertainty. Compare matched direct and
  supervised C++23 workloads, separating clean and incremental builds.
  Exercise configuration, compilation, test and environment failures,
  denied launch, timeout and cleanup. Demonstrate installed consumption.
- **BT-123-04 A.** Disposable hosted Linux preparation may provision
  a finite task limit derived from observed build needs and allow only
  necessary staging writes. Independently verify controller and migration
  denial, exclusion of external entrants and empty trees after each stage.
  Keep all products, tests and tools unprivileged. No maintainer PC
  execution or weaker fallback. Windows retains private bounded jobs.

The [Task 122 fixture](../../.github/scripts/qualify_linux_tool.sh)
denies new file write opens and limits each leaf to two tasks. It cannot
qualify a real build unchanged. Do not assume a killed destination can
be reused. A trusted host must bind each path to its intended workspace
role. Working-directory membership alone does not establish that role.

## BT-123-05 — What does a successful test stage prove?

**Pending.** In an [isolated CTest 3.31.6 experiment](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304342225),
an empty suite and a disabled-only suite returned 8 with
`--no-tests=error`. A skipped-only suite and a mixed pass/skip suite
both returned zero. Exit status cannot establish mandatory test coverage.

- **A (recommended).** Distinguish command completion from validation.
  Require bounded evidence covering every expected mandatory test.
  Block validation and progression on missing, skipped or uncertain
  mandatory results. This needs an explicit evidence contract.
- **B.** Report command success only and leave coverage verification to
  the caller. This keeps the adapter smaller but requires every consuming
  workflow to provide its own check.

No report format, parser dependency or new public signature is approved
by this proposal. M12-E05 remains open.
