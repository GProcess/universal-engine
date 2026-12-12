# Task 012.1 local verification

Working tree based on integrated PR #8, engine 0.0.1. These are local observations.
Integration, independent review and the new hosted job remain pending.

## Build and examples

The [tutorial](../guides/start.md) records the commands. Ninja 1.13.2 built the final C++
sources with six parallel jobs. Windows used the x64 MSVC developer environment and existing
preset directories. Fedora used a fresh Linux-native WSL copy with matching SHA-256 values
for tracked and untracked inputs. A separate final comparison covered 111 files. No packages were installed.

| Host | CMake | Python | Debug AUTO | Release AUTO | Debug OFF |
| --- | --- | --- | --- | --- | --- |
| Windows x64 MSVC 19.51 | 4.2.3 | 3.14.10 | 21/21 | 21/21 | 18/18 |
| Fedora WSL x64 GCC 16.2.1 | 4.3.0 | 3.14.8 | 21/21 | 21/21 | 18/18 |

The Debug CLI produced the documented help, version and invalid argument outputs and exits.
The [controlled host](../guides/host.md) printed the expected line and exited 0 in all six
configurations. Architecture C++ blocks compiled individually under strict warnings in AUTO.
The runtime block compiled in OFF too. No standalone execution claim applies to those blocks.
OFF generated no native library rule. On Fedora, configure with `-DCMAKE_SYSTEM_NAME=Generic`
in fresh directories omitted native in AUTO and rejected ON with the required-target message.
This simulates target selection only. On Windows,
`cmake --preset debug -B build/doc001-on -DUNIVERSAL_SYSTEM_NATIVE=ON` generated a native
library target (configure inspection only). Both focused CTest selections from the host guide
also passed on Windows Debug. These repeat cases in the matrix above.

## Editorial and tooling review

The [portal](../README.md) leads to first use, troubleshooting, contract lookup, security
and release gaps without an online viewer. Review compared historical codes, mask assertions,
optional startup and stop, visibility, shared activation, nested filtering, quarantine and
transfer constraints with the [ledger](README.md). Historical timing observations were
transcribed from reports and local logs. No new benchmark campaign or production security
review was performed.

Use the [validation commands](../metadata/README.md) for structural checks. The workflow
adds a read-only Ubuntu job alongside the unchanged build matrix. The author checked source
and text alternatives only. No local Mermaid CLI was available. Rendered layout, assistive
technology, keyboard, contrast, reduced motion and print checks remain open.

### Reproduce the trace review

Run the [offline checks](../metadata/README.md) with both output modes. For each row,
use `--lookup` on the decision and follow its cases edge. Look up the suite to check the
incoming decision. For H1 also open [R1](README.md#r1) and check the disclosure assertions.

| Decision | Suite | Inspection focus |
| --- | --- | --- |
| [DD001-H3](../design/DD001.md#dd001-h3) | error_allocation | Positive control, failed attachment and assignment retry |
| [DD002-C3](../design/DD002.md#dd002-c3) | system_provider | OS failure preserved at zero successes |
| [DD003-C5](../design/DD003.md#dd003-c5) | system_native_integration | Direct successes and complete report on the current host |
| [DD004-H2](../design/DD004.md#dd004-h2) | runtime_lifecycle | Retained optional error after successful finish |
| [DD005-H1](../design/DD005.md#dd005-h1) | registry_concurrency | Participant, filtered, revoked and late callers |
| [DOC001-H2](../design/DOC001.md#doc001-h2) | docs_tests | Temporary fixtures and inverse lookup |

Windows and Fedora each passed 20 validator tests, all six round trips and JSON parsing. The validator
reported zero integrity errors and two cautions about visual review and incomplete historical
sources. The final index resolved 332 nodes across 46 Markdown documents.
During development, comparison of visible traces with metadata caught a missing
contender case link and incomplete local evidence links. Restoring those links cleared the
findings. Mapping completeness says nothing about exhaustive behavioral coverage.
