# Tasks 089.1–089.4 — Documentation and SDK closure reconciliation

Status: closure candidate; qualify and integrate before opening 089.5.
No prerelease identity, version transition, tag or publication authorized.

## Exact basis

Reviewed main `25b208bf8b21d860dca97c70400666ee1d5a78aa`, tree `efba8220416673f40f7ce1d519aad56640866d94`.
Only protected main remains, with no open PR at the review checkpoint.
The [approved M08 plan](m08-task-plan.md) governs closure. Retain G09
until the separately approved technical prerelease identity, and G10
until integrated candidate/final acceptance and publication gates.

## Exit criteria and findings

| Gate | Actual evidence and disposition |
| --- | --- |
| 089.1 F01: current navigation and historical context | README index checked against the nontruncated current Git tree: 70 unique document links, exact equality with all 70 docs Markdown paths. PRs 103–106 separate historical qualification, Task 027 restrictions and current Task 028 CLI, architecture and optional native/remote profile guidance. Correct one remaining SDK sentence that described ABI qualification as future; 087 is already qualified. |
| 089.1 F02 / 088.1 F01: installed links | [Distribution 315 independent final audit](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069721867) and [full inventory receipt](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069503775): actual three toolchains, Runtime/SDK/Complete 2/68/70 documents, 1/627/633 ordinary relative inline links, 0/42/42 fragment occurrences, no missing paths or unmatched source headings. Offline paths and source fragments checked; not a claim that every external URL or rendered anchor was visited. |
| 089.1 F03 / 088.1 F02: duplicate documentation | Same original nine archives: 5/270/273 files, no duplicate Markdown byte content, shared files match within each toolchain. All 70 Complete documents matched pinned Git blobs. Replaces the old flat-name layout and 23 duplicate pairs. |
| 089.1 F04: exact-version examples | PR 107 and [independent relocated SDK journey](089-4-independent-sdk-journey.md); exact 0.6.0 snippets from the final GCC SDK built and ran without engine checkout; separate incompatible 999.0.0 configure refused. Refresh examples for the approved RC identity. |
| 089.1 F05: semantics, layout and diagrams | PRs 104–106 technical review, PRs 110–114 member references, independent declaration checks, actual 181 render review and [PR 117 corrected renders and integration](https://github.com/GProcess/universal-engine/pull/117#issuecomment-8070175108). Two corrected diagrams readable; retain 179 unchanged. Minor readable self-message/lifeline overlap accepted in the focused render receipt. No new semantic mechanism or claim of exhaustive formal correctness. |
| 089.2: stable C++ API and ABI/protocol references | PRs 107–114 and [approved stabilization](086-5-api-contract-stabilization.md), [compatibility qualification](087-2-3-compatibility-qualification.md). Reconciled all 84 unique public header rows across ten reference decision records and the SDK navigation table against actual current tree; no missing, extra or mismatched reviewed blob. All 98 installed header blobs match the stabilization inventory, including 10 internal C++ headers and four C ABI headers. The guide links to mechanism-specific references; independent actual compilation checked 252 named C++ references and ten C ABI signature pairs in C11 and C++23. [387 declaration bullets](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069744203) match designated headers across 21 documents and 32 headers. Member-reference review is scoped to the declared public contract, not all private members, standard-library overloads or arbitrary instantiations. |
| 089.3: guides and executable examples | [Guided installed examples](089-3-guided-examples.md), PR 115. README routes readers to CLI, SDK, architecture, extension, isolation, compatibility, security, performance and contributing material; SDK guide provides incremental scenarios, prerequisites, optional build targets and troubleshooting. Retain tested existing examples rather than introduce new unqualified executable snippets. |
| 089.4: independent journey and support | PR 116 original SDK/Runtime journey: minimal separate consumer, exact-version refusal, relocated prefix with spaces, actual CLI help/version/read and missing-file refusal, 27 of 29 wider example targets passed in the independent Linux environment (including portable Windows refusal). Preserve the historical privileged-host Linux preparation refusal and unexecuted mediated resource target. New actual hosted Distribution 315 six Linux and three Windows consumers qualified native preparation, LPAC/Linux profiles and mediated execution; this is not a second local Windows developer journey. Upgrade/removal/rollback and security reporting guidance checked against current distribution and security policy. |

The manual Distribution 315 run is at
`a1077971310bc9b6541df76d2b0754c73fed69a7`, not the current
main revision. Its nine original final archives were independently
audited; all 16 jobs succeeded. PR 117 changed only two Mermaid
definitions and development records; its [five exact-main assessments](https://github.com/GProcess/universal-engine/pull/117#issuecomment-8070175108)
retain previous native evidence. The final SDK prose correction in
this closure candidate changes neither executable fences nor membership.
Current and final RC archive bytes must be refreshed by the next
applicable full distribution qualification; no new archives claimed.
No prior native qualification rerun is necessary solely to record closure.

## Unpublished release-note scope

The latest published release remains
[v0.6.0](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0),
published 2026-12-24. Its release notes already cover typed composition,
bounded control, recursive extension and restrictive authority. Do not
present those as newly introduced by the future RC.

Draft scope for the later candidate-specific notes, subject to the actual
089.5 qualification:

- V1 foundation acceptance, source-contract stabilization and representative
  Windows/Linux operational, security and resource qualification.
- Independently versioned C ABI, wire and schema compatibility, explicit
  selection and refusal; no cross-toolchain C++ ABI guarantee.
- Build, test and benchmark consolidation, critical-path coverage,
  bounded fuzzing, static analysis and standalone installed-header controls.
- Relocatable Runtime, SDK and Complete archives with shared documentation
  hierarchy, optional dependency handling, integrity/provenance evidence,
  dependency inventory, security reporting and scoped reproducibility.
- English reader-oriented guides, public API/ABI references, executable
  installed examples, migration/rollback and troubleshooting guidance.

Compatibility and support: preserve the declared qualified Windows x64
MSVC and Linux x64 GCC/Clang configurations, explicit optional OpenSSL
remote component and separately selected supported confinement profiles.
Trusted native integration is not arbitrary untrusted-code execution.
No mandatory daemon, universal operating-system support, universal ABI,
absolute isolation, authenticated provenance or byte-reproducible build
claim follows. Retain the actual toolchain, dependency, archive and
qualification limits. Exact version selection and fresh consumer builds
remain required; upgrade to a separate prefix, retain previous compatible
installations for rollback, and follow the private security reporting
policy. The exact candidate notes, hashes, asset manifest and release
publication must be based on future actual qualified artifacts, not
on this draft.

## Next gate

Upon qualified integration, close the reviewed 089.1–089.4 scope
and advance only to the 089.5 collaborative decision on prerelease
identity. The approved plan explicitly requires that decision before
constructing the RC. CMake currently declares numeric 0.6.0 and uses
ExactVersion package selection; the package name and build metadata
consume the numeric version. A prerelease identity must distinguish
the candidate from stable 1.0.0 for consumers and provenance without
silently changing the approved public ABI or wire versions. Discuss
the alternatives before implementation. Full exact-candidate and main
qualification, all Q-01–30/O01–40 and additional mandatory scenarios,
independent original distribution audit and distinct publication
approval remain mandatory. No release authorization.
