# Task 089.1 — Canonical installed documentation layout

Status: candidate; full qualification and independent archive audit pending.

[Initial audit](089-1-documentation-audit.md) · [Approved M08 plan](m08-task-plan.md) ·
[088.1 findings](088-1-distribution-inventory.md) ·
[Initial navigation closure](https://github.com/GProcess/universal-engine/pull/96#issuecomment-8049022798)

## Scope and compatibility

Base: `04464a5774da66dc889e2bddfc65e8752ec9157f`, tree
`5b1966563069a9db872443391e0f8fe0fc5af3d0`.
The approved API/ABI boundaries retain all published headers, library and
binary interface names, native compatibility policy, CMake targets and
ExactVersion selection. The pre-1.0 document bookmarks are not declared
stable native contracts. Record their migration explicitly; no aliases,
symlinks or duplicated full documents are introduced.

Use the same canonical relative paths in every distribution:
`<data-dir>/docs/`. Runtime receives a concise user guide grounded in
app/Main.cpp (actual no-argument, help, version and read commands). SDK
retains its 21 previously shipped documents and adds 46 documents
reachable through their existing relative references. This is the
transitive closure of those links, excluding the common compatibility
document. The sole additional Complete-only existing document is the
long-term ecosystem vision. Preserve all original documents, historical
qualifications and examples. No product implementation or SDK interface
is changed. The 35 repository-only relative references in seven
documents are made explicit online links to the pinned baseline.

The extra SDK documentation is a deliberate cost: 941424 original bytes
for 67 documents versus 194555 for the previous 21, or 746869 additional
uncompressed bytes before this candidate's edits. This avoids turning
linked technical and architectural reference material into network-only
guidance. It adds no mandatory engine dependency, binary or runtime
resource usage. Actual compressed size must be measured from the archives.
Reevaluate the final SDK documentation inventory after 089.2–089.4.

## Component and profile inventory

| Owner | Canonical documentation |
| --- | --- |
| Common | distribution-compatibility.md |
| Runtime | user-guide.md |
| SDK | 67 linked documents, explicitly enumerated |
| Documentation | Remaining tracked docs (currently universal-vision.md) |

Install and packaging declarations are intentionally checked against
each other. The independent manifest maps canonical installed paths
directly to tracked source blobs and forms the Complete union only
after checking component disjointness and source mapping consistency.
Each document has a single installed owner. Additional Complete-only
Markdown remains included by the existing tracked documentation rule.
The previous flat usage.md, distribution-compatibility.md and 21 SDK
document names are removed from the installed layout, not from source
history. The relocated consumer test follows the new SDK guide path.

| Profile | Previous file count | Candidate expected |
| --- | ---: | ---: |
| Runtime | 5 | 5 |
| SDK, including library-only | 224 | 270 |
| Complete | 295 | 273 |

Expected Complete change: remove 23 duplicate installed copies, add
one concise user guide. Runtime keeps two Markdown documents, SDK has
68 and Complete has all 70. All counts are planned manifest values,
not measured archive contents. Every previously shipped SDK source,
header, library, CMake package file and other non-document path is
preserved.

## Qualification

The initial hosted impact check exposed a circular import through the
provider receipt and manifest tools. Extract the existing fence/link
grammar unchanged into a dependency-free shared helper; both impact and
archive verification import it. Retain all original controls.

The independent archive auditor verifies ordinary relative inline
links in canonical installed documentation against the actual archive
members, using the existing impact Markdown fence/link grammar.
External URLs and fragments are not validated; rendering and complete
Markdown syntax support are not claimed. Preserve prior source-hash,
CRC, metadata, path/type, sidecar, parity and provider-digest checks.
Regression controls cover missing, absolute, network-path and file URL
targets, encoded backslashes, fences, external links, and exact
candidate profile membership and source link closure. The independent
manifest and installed consumer must both agree with actual packaging.

Require full pre-integration qualification and independent byte audits
of all five original outer and eleven inner archives, including
library-only distributions. Verify post-integration main qualification
under the active policy; no historical archive claim may substitute
for changed membership. Do not claim F01/F02 closed until actual
profile link, inventory and duplicate checks pass. The stale exact
SDK example version, semantic contract review, diagram rendering and
the independent documentation-only consumer journey remain separately
required under 089.1–089.4. No publication or protection change.
