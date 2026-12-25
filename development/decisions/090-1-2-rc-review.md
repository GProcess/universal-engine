# Task 090 — Published candidate review and finding dispositions

[Approved M08 checklist](m08-task-plan.md#mandatory-v1-acceptance-checklist) ·
[Roadmap exit criteria](../../docs/roadmap.md#114-exit-criteria) ·
[Candidate qualification](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074526434) ·
[Publication receipt](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074715743)

## 090.1 — Independent review of the published candidate

Reviewed 2026-12-25 against the direct tag v1.0.0-rc.1, commit
`576ad8151d872be1d713206dd9b59d37eb2037c3`, tree
`742e559f211cf547d0f7b4afd1c897510d92c682`. The inputs were a clean
checkout and the public release downloads. The review below distinguishes
fresh observations from the hosted qualification of that same revision.
It covers representative paths and the full inventory. It makes no claim
of a second human review or exhaustive proof of all implementations.

### Structure, contracts and ownership

- The Git tree contains 579 regular files, all mode 100644, with unique
  case-folded paths. The 104 production files in include, src and app total
  26,459 lines. The largest is ExternalProcess.hpp at 956 lines. The four
  compiled core sources in [CoreTargets](../../cmake/CoreTargets.cmake)
  remain separate from process management, remote communication and the CLI.
- Rebuilt the [082](082-architecture-minimality-audit.md) literal include
  graph from the current headers, including conditional branches. All 287
  distinct internal edges resolve. A topological sort succeeds for the 98
  headers and separately for the 16 groups with 56 cross-group edges.
  The longest header chain has 17 vertices. The graph measures source
  coupling only.
- Compared every header with the [086.5 inventory](086-5-api-contract-stabilization.md).
  The sole blob change is [Version.hpp](../../include/ue/Version.hpp)
  under [RC-0895-01](089-5-rc-identity.md). The published GCC SDK matches
  all 98 source texts. The [SDK table](../../docs/sdk-integration.md#v1-public-source-contract)
  lists all 84 public C++ header families. Ten detail headers remain
  internal and all four C headers retain their original identities.
  Generated type comparisons from the ten exported name/type pairs in the
  delivered [ABI reference](../../docs/abi-compatibility.md). All ten
  compiled against the public SDK in both C11 and C++23 with GCC 14.2.0,
  pedantic errors and warnings as errors. Retain the [087 layout and
  wire controls](087-2-3-compatibility-qualification.md) for the actual
  qualified profiles. C++ source support does not imply binary portability.
- Built an independent mixed C/C++ Release consumer using the public GCC
  SDK under a prefix containing spaces, GCC 14.2.0, CMake 3.25.2 and
  Ninja 1.13. No engine checkout was used as a build input. The core
  imported without remote or a transitive link library. A separate
  configure refused the correct RC string with a non-EXACT numeric
  request, then accepted the exact request in the same project.
  The executable checked numeric and full identity, ABI 1.0 constants,
  empty and embedded-NUL path refusal, file ownership transfer, moved-from
  refusal, exact binary read, EOF, close and subsequent refusal. Exit 0.

### Protection, privacy and resources

The [protected invocation path](../../include/ue/invocation/ProtectedInvocation.hpp)
checks the bound operation and request, checks authority before execution
and preserves enforcement failures. The [integrated consumer](../../examples/sdk-consumer/M07Integrated.cpp)
checks that early refusal prevents policy calls and writes, including the
interaction, correlation and revocation branches. Retain the actual nine
hosted consumer results for native confinement, mediated failures and
independent-process communication. The [083 boundary dispositions](083-security-privacy-qualification.md)
still require trusted native code, synchronized authority lifetimes and
the specified OS facilities. No enlargement of the supported profiles.

Fresh Linux x86-64 privacy control on both published Runtime executables:

| Compiler | Executable SHA-256 | Cases passed |
| --- | --- | ---: |
| GCC | `09a77ea6650e8d09b5df4bc6691ef686614ba0cc3209207d669460182827220b` | 6/6 |
| Clang | `5d2d27c624a64625e392016825bdcdd8b78b6caed8a8ceb136711f9fdda0e627` | 6/6 |

Direct syscall tracing was unavailable. Applied an additional seccomp
filter to disposable children only, terminating on x86-64 socket calls
41–55, 288, 299 and 307 and process creation calls 56–58 and 435.
Separate socket and fork controls both terminated with SIGSYS.
With only PATH and C locale, closed extra descriptors and separate output
pipes, checked identity, help, version, an exact 32-byte binary read and
two refusals for a missing file and unknown option. Diagnostics omitted
the supplied markers. No filtered call terminated a CLI. This exercise
covers these calls and inputs only. It adds no Windows trace, blanket
telemetry guarantee or production dependency.

Both published Linux CLIs require at most GLIBC 2.34, GLIBCXX 3.4.26,
CXXABI 1.3.9 and GCC 3.0 among the versioned symbol families inspected
with readelf. These are observations of the files, not minimum supported
OS versions. The [085 measurements](085-resource-performance-qualification.md)
and [086.2 cost review](086-2-code-file-refactoring.md) distinguish codec
generality from a regression. The RC hosted measurements retain the idle
baseline and one additional selected worker. No new numerical SLA.
The [concurrency tests](../../tests/ConcurrentExecutionTests.cpp) include
256 ownership cycles and 128 cooperative lifecycle cycles with explicit
synchronization. Keep the [086.4](086-4-quality-regression-assurance.md)
coverage, mutation, fuzzing, analyzer and sanitizer limits. Race freedom
and controlled cross-host timing remain outside this evidence.

### Exit criteria and remaining work

| Area | Evidence and 090.2 disposition |
| --- | --- |
| Operational foundations and platforms | Reconciled the [081 ledger](081-operational-coverage-audit.md) with the [084 map](084-platform-qualification.md) and RC receipt. All 40 O identities, 30 Q rows, A-01–03 and AR-01–10 retain their exact candidate evidence. Windows x64 MSVC and Linux x64 GCC/Clang only. |
| Code and repository | [086.1 findings](086-1-codebase-repository-audit.md) F001–F003 retain regression and extraction evidence. F004–F006, F011 and F014 retain [build and harness separation](086-3-build-tooling-refactoring.md). F007–F010 and F013 retain the scoped results above. Only main remains. No further refactoring justified by size alone. |
| Documentation and independent SDK | F012 and [088.1](088-1-distribution-inventory.md) F01/F02 retain the [navigation and example checks](089-1-4-pre-rc-closure.md) and actual RC profile verification. Correct current status as described below. Keep the historical records intact. |
| Distribution, installation, security reporting and provenance | All 18 public downloads match staged originals, including nine sidecars. Keep the [private reporting policy](../../SECURITY.md), [088.3 inventory scope](088-3-supply-chain.md), RC-specific SPDX and [OpenSSL dispositions](089-5-openssl-maintenance.md). F03 retains [088.4 reproducibility limits](088-4-provenance.md). Independent Windows builds differed. No reproducible-binary claim. |
| Candidate and blocking findings | No blocking product defect identified in this review. The one current-status finding below requires the documentation checks. No change to executable inputs or shipped assets warrants a further RC on this evidence. |
| Final qualification and publication | G10 remains open. Obtain the 090.3 transition decision before removing the suffix. Update examples and status for the actual version, exercise stable selection and RC refusal, refresh dependency dispositions, run full PR and main matrices, audit all original profiles and prepare the final SBOM and manifest. Require separate 090.4 approval for the exact release. |

## 090.2 — Current-status correction

**090-F01.** The README still described RC authorization as pending.
The roadmap listed 0.6.0 for development, pending OpenSSL qualification
and outstanding SDK work. These statements conflict with the published
identity, completed checks and receipts. Distinguish the stable version,
prerelease and ongoing final review in both entry points. Update
continuity and retain immutable evidence. The roadmap is installed in
SDK and Complete, so this correction affects future documentation bytes.
It does not replace the published archives. Use both documentation
impact phases against the verified RC baseline and record their outcome
in the PR before closing 090.1 and 090.2.
