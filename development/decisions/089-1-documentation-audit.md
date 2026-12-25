# Task 089.1 — Documentation audit and navigation

Status: initial inventory and repository navigation increment; not closed.

[Approved M08 plan](m08-task-plan.md) · [088.1 inventory](088-1-distribution-inventory.md) · [088.4 provenance](088-4-provenance.md) · [Task 088 closure](https://github.com/GProcess/universal-engine/pull/95#issuecomment-8048892083)

## Pinned baseline and actual inventory

Main `b350f521c6c4706777f39ab0f604bb733536d05d`, tree
`10859dde48a6dba5f5de84d25dce570a861a7387`.
The GitHub recursive tree was not truncated: 586 entries, 543 regular
blob entries, 69 Markdown documents under docs/ (965351 bytes), 63
Markdown records under development/, 98 installed headers and 97
consumer source/build files under examples/sdk-consumer/.

Fetched all 69 product documents at the pinned revision and compared
their returned blob IDs against that tree. All 69 matched. A preliminary
structural scan of prose outside triple-backtick fences checked ordinary
inline relative Markdown link paths against the tracked tree; no missing
destination was found in that scan. This was not the complete Markdown
grammar, fragment/anchor verification, external URL verification,
Mermaid rendering, semantic contract review or executable example test.
The repository's impact checks and subsequent qualification remain
required.

The repository README listed only a subset of the documents and mixed
historical development narratives with current usage. It called the C ABI
planned, M08 planned, and the project in its initial development phase.
These statements are stale against the qualified native ABI, release
v0.6.0 and actual M08 closure receipts. The CLI source implements the
no-argument/version/help/read commands; do not describe the distributed
application as an already implemented universal daemon. The installed
CMake configuration exports ue::core and conditionally ue::remote with
OpenSSL and platform dependencies. Preserve the existing C++23, ABI,
security and compatibility decisions.

## Reader-oriented repository navigation

The [repository README](../../README.md) is the initial navigation entry.
Every one of the 69 existing product document paths is indexed exactly once
in the following reader-oriented groups, with historical qualifications
separated from the primary guidance. Existing technical document paths
and contents remain intact in this increment.

| Group | Documents |
| --- | ---: |
| Start here | 5 |
| Architecture and design | 5 |
| Native C++ foundation | 5 |
| Dynamic information, contributions and authority | 9 |
| Execution and interaction | 9 |
| Native extension and ABI | 9 |
| Isolation and distributed interaction | 9 |
| Composition and recursive extension | 9 |
| Development and qualification history | 9 |
| Total | 69 |

The README status and roadmap reconcile the closure of 088 and the active
089.1 gate. The original README non-Mermaid fenced examples are retained
unchanged. No release identity, source contract or packaging rule change.

## Installed navigation and packaging findings

| Finding | Evidence | Required disposition |
| --- | --- | --- |
| 089.1-F01 | README and roadmap mixed historical phase wording with current state. | Initial entry point corrected; review remaining product guidance against actual source and qualified scope. |
| 089.1-F02 / 088.1-F01 | Prior independent audits reported 12/12 missing Runtime relative-link occurrences, 20/78 SDK and 65/476 Complete in PR 94 main. The tree-level scan cannot establish installed navigation. | Establish a coherent path model and test extracted profiles. Distinguish offline product links from explicit online repository references. |
| 089.1-F03 / 088.1-F02 | Install.cmake installs initial-cli.md as usage.md, 21 SDK documents and distribution-compatibility.md in the data root, plus the 69-document tree for Complete. Package.cmake enumerates matching flat documents and globs docs/*.md recursively. PR 94 identified 23 duplicate pairs and 222357 redundant uncompressed bytes. | Evaluate shared paths for all profiles with a single canonical copy in Complete; preserve standalone usability and qualify all affected package consumers. |
| 089.1-F04 | sdk-integration.md contains an exact 0.4.0 CMake example while CMakeLists.txt declares 0.6.0. 088.1 records two stale SDK version selections. | Align examples with the tested package identity in 089.2; exercise positive and negative installed consumer cases, then refresh for RC/final. |
| 089.1-F05 | Long technical documents combine conceptual material, examples, implementation history and old measured observations. Several smaller documents use inconsistent title/heading granularity. | Preserve precise contracts and historical qualification records; review semantics, terminology, current limitations, anchors, diagrams and examples in the remaining 089.1–089.4 work. |

### Packaging alternatives

- Preserve flat installed names and retain the full docs tree in Complete:
  least immediate change, but retains broken links and redundant material.
- Use one shared documentation hierarchy across Runtime, SDK and Complete:
  enables consistent links and eliminates duplicate payloads, but requires
  intentional install/package manifest and consumer path changes.
- Introduce redirects or copies: may ease a transition, but risks offline
  failure or retaining duplication; do not assume platform symlink support.

Prefer a single shared hierarchy, subject to checking existing installed
contract commitments and all profile entry points. No packaging implementation
or removal is included here. Do not copy development records into distributions
merely to satisfy repository-only links. The actual layout, file inventory,
offline link checks, external references, complete independent SDK journey and
full package qualification remain open under 089.1–089.4.

## Qualification boundary

This increment changes only the README, roadmap, continuity and this decision.
The existing 69 product document paths and all product source, build rules,
examples and installed paths are unchanged. Require documentation impact
qualification on the PR and main; the prior binary evidence may be retained
only if the active policy confirms eligibility. The changed roadmap would
appear in a later Complete build. Do not claim a new archive audit or close
089.1 on this initial record. The full product documentation and independent
consumer gates remain mandatory before 1.0.0-rc.1.

## Historical-context increment

The seven existing milestone qualification records M00 and M02–M07 receive
a separate historical context annotation after their H1. Preserve every byte
of the original records, including claims, dates, version statements,
measurements, examples, diagrams and references. The annotation directs the
reader to the existing roadmap for current status. No installed path or
package membership change. This addresses part of F01/F05, not their complete
closure. The [qualified impact classifier](https://github.com/GProcess/universal-engine/pull/102#issuecomment-8064161467)
permits this narrow change only when actual PR/main classifications retain
the preceding native baseline. No new archive bytes are claimed; the next
full distribution must contain the annotations and verify their links.

Remaining semantic findings include the Task 027 standalone application's
superseded argument restrictions (Task 028 and the current user guide are
the relevant current guidance) and both exact 0.4.0 SDK examples. Preserve
historical diagnostics and measurements while adding clear current guidance.
Align executable examples to the actual package identity and test the
documented consumer under 089.2–089.4. Technical documentation and changed
examples retain full qualification. No release publication authorized.

## Architecture, native and dynamic guidance

Base `b1e3033d18879b4dfc26ba2ee58f8535c2ee96b5`. The [historical annotations and CI experiment](https://github.com/GProcess/universal-engine/pull/103#issuecomment-8064359673)
are closed. This increment addresses part of F01/F05. It preserves the
original milestone records, decision tables, diagrams, examples, numerical
observations and public contracts.

| Reader question | Evidence checked | Disposition |
| --- | --- | --- |
| Which design choices are still open? | Fundamental model §18, operational architecture §13, Task 081 ledger and Tasks 082–088 receipts | Separate design scope from implementation references and current G09/G10 work. |
| What does the executable accept? | app/Main.cpp, tests/StandaloneTests.cmake, cmake/Install.cmake | Preserve the Task 027 diagnostic in context and point to Task 028. The SDK can link to initial-cli.md. Only Runtime and Complete include user-guide.md. |
| What grants access and what can block? | src/authority/FileReadAccess.cpp, src/behavior/ReadUpTo.cpp, execution lifecycle, completion, cancellation and temporal headers | Distinguish the open stream from mediated authority and waiting from stopping a synchronous operation. |
| How do declarations become effects? | Information, contribution resolution, invocation and authority headers and M03 qualification | Link the separate mechanisms and scope old version statements to their task snapshots. |
| What crosses a binary boundary? | ue/abi/Extension.h, ue/boundary/Frame.hpp and cmake/UniversalEngineConfig.cmake.in | Distinguish native errors, query status, framing, package identity and optional remote dependencies. |

Technical changes require the full PR matrix and independent archive audit.
Check the new text and the seven PR 103 notes in SDK and Complete, with
Runtime retaining its own guide. Apply the actual main classification.
No changed product mechanism calls for new controlled local timing.
Further work includes the remaining technical families, diagram and
fragment checks, F04 example versions, and the independent installed
journey. No Task 089.1 closure or release claim.

## Execution through composition

The [PR 104 qualification](https://github.com/GProcess/universal-engine/pull/104#issuecomment-8064891682)
verified the seven historical annotations and the architecture, native and
dynamic guidance in actual SDK and Complete archives. The [PR 104 review](https://github.com/GProcess/universal-engine/pull/104#issuecomment-8064669888)
also identified a message sequence parse failure. This increment continues
F01/F05 at `c996a2d0c7cac540ddb818dba47a33f09b067e51`.

| Topic | What the reader needs to distinguish |
| --- | --- |
| M04 execution | A lifecycle record reports state. A worker runs code. A completion observer may see a result before worker exit. Context views borrow their inputs. |
| M04 interaction | Direct attempts and waiting variants have separate storage and behavior. Message admission does not report processing success. |
| M05 native extensions | Discovery, dependency planning and ABI compatibility each have limited scope. Trust must precede execution, including native load. |
| M06 isolation | Task 064 describes portable admission. A simulation cannot confine a child. Tasks 065 and 066 provide distinct, explicitly selected native profiles. |
| M07 composition | Validation, ordered execution, structured control and recursive execution are separate. A selected extension does not acquire the host's responsibilities. |

Checked the relevant public headers and integrated scenario records.
The sequence in [Messages](../../docs/messages.md) now uses one message
label without a statement separator. The discovery flowchart labels
the existing load-time obligation. The local grammar check covers 181
Mermaid blocks in 62 documents. It uses sequence parsing and a syntax-only
pass for flow and state diagrams without their semantic actions. This
does not establish rendering, layout or visual correctness. Retain the
visual review and documented example checks. No change to contracts,
installed paths, executable examples or qualification history.

The [PR 103 raw log supplement](https://github.com/GProcess/universal-engine/pull/103#issuecomment-8064560976)
resolved the earlier temporary provider log limitation. The separate
PR 104 GCC retrieval failure required a complete new Distribution attempt
because the producer and consumers share an attempt-specific manifest.
The other four successful workflow results were retained. No CI policy
change follows from that incident.

## SDK terminology and installed navigation

Base `907e6b218fa1f8e7c40e33c4b90ae763da52caf4`. The [PR 105 integration receipt](https://github.com/GProcess/universal-engine/pull/105#issuecomment-8065154453)
closes the preceding increment under exact-tree equivalence; its original
artifact audit and two visual diagram checks remain applicable to that tree.
Do not repeat those qualifications solely to update continuity.

The SDK guide still described nine installed technical references as
repository or Complete material. All nine names occur in the SDK
installation list in cmake/Install.cmake; the same hierarchy is used by
SDK and Complete. Replace that stale guidance with explicit relative
links. The pinned recursive tree contains 98 installed-source headers,
including ten detail headers; installation is distinct from the approved
public contract. Clarify trusted in-process/native child execution versus
separately selected Windows and Linux native protection profiles, and link
to the existing local/remote interaction and distribution guidance.
The installed CMake configuration requests OpenSSL only when the remote
component is selected. These are navigation and terminology corrections,
not changes to supported behavior, SDK membership or authority policy.

Keep the original non-Mermaid fenced examples unchanged; F04 and the
major-only version example remain 089.2 work. The previous visual sample
is retained; no additional rendering is claimed here. The remaining
fragment/visual review and independent installed journey are outstanding.
Technical document changes require full PR qualification and an independent
archive audit; apply the actual integration classification on main.

## Installed documentation review and independent next work

[PR 106 is qualified and integrated](https://github.com/GProcess/universal-engine/pull/106#issuecomment-8065631242)
at 82381d4f98e1b4bad081354d57d9aabee913395d. Its independent archive
receipt and [source fragment review](https://github.com/GProcess/universal-engine/pull/106#issuecomment-8065362916)
establish the corrected SDK navigation and four relative fragment
occurrences, all matching the existing public-source-contract heading.
No new rendered-anchor or visual proof is implied.

Rechecked the original GCC Complete artifact 17847177397 against its
provider SHA-256 and inner sidecar, then inventoried its 70 product
documents and 181 Mermaid blocks in 62 documents: 159 flowcharts,
13 state diagrams and nine sequence diagrams. This is an inventory,
not a new rendering claim. Browser navigation is unavailable in the
current environment; retain the outstanding visual review rather than
waiving it. The PR 105 visual sample remains applicable. Advance the
independent, already approved minimal SDK example work under 089.2 in
parallel; do not mark 089.1 closed merely because this work advances.

## Exact-current rendering and readability correction

The [actual render review](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069971476)
uses all 181 diagrams from the independently audited Complete archive
at a1077971310bc9b6541df76d2b0754c73fed69a7. All images decoded, none
blank or clipped at an image boundary. Two presentation observations:
small labels in the twelve-dimension overview (diagram 175), and
text extending beyond colored boxes in the local authentication
sequence (diagram 113). Use left-to-right layout for the former and
explicit line breaks for the latter. Preserve every dimension, edge,
participant, message, note and authorization step. Require actual
rendered review of the two changed diagrams before integration; retain
the unchanged 179 original renders. This is not a new engine contract,
new archive, or exhaustive semantic proof.

The [exact-main manual Distribution receipt](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069721867)
records 16/16 jobs and independent original final archives across all
three toolchains. Independent installed reference checks cover 252
named C++ references, ten C ABI signature pairs, and
[387 declaration bullets](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069744203).
Retain applicable native evidence under the technical Markdown impact
policy; do not claim new archive bytes. Remaining semantic closure
and the separately approved RC identity are not implied.
