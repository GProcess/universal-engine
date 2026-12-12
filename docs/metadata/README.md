# Index and offline validation

[DOC001](../design/DOC001.md) governs this [version 1 index](index.json).
Use Python 3.10+ for union annotations and the standard library. Python is optional for building and using the engine.
Run from the checkout root. Substitute `python` for `python3` in Windows PowerShell.
The [exercised versions and results](../evidence/local.md) describe local scope.

```sh
python3 -B -m unittest discover -s tools/docs
python3 -B tools/docs/validate.py
python3 -B tools/docs/validate.py --format json
python3 -B tools/docs/validate.py --lookup DD005-H1
python3 -B tools/docs/validate.py --lookup registry_concurrency --format json
python3 -B tools/docs/validate.py --lookup R1
```

Exit 0 permits warnings, 1 means integrity failure or unknown lookup, 2 means invalid
arguments (usage on stderr). JSON contains `diagnostics`, per-cycle `cycles`, `totals`
and optional `lookup`. A null line means a file or graph finding. Both modes use the same
[validator](../../tools/docs/validate.py). The [tests](../../tools/docs/test_validate.py)
use temporary trees. Symlink tests skip only when the host cannot create links.

## Trace a change

Follow [DD005-H1](../design/DD005.md#dd005-h1) to the current registry sections,
[dispatch](../../src/registry.cpp), [contenders and restricted_waiters](../../tests/registry/concurrency.cpp)
and [R1](../evidence/README.md#r1). The suite lookup lists H1 among incoming case references
and R1 as an incoming verified_by reference. R1 points to the suite and lists H1 as incoming. For the integration SHA follow
the design's `introduced_in` edge to its task and the [job ledger](../evidence/ci.json).
For release impact follow the task to [v0.1.0](../releases/v0.1.0.md).
Without Python search for the quoted ID in the index, including references in other rows.

## Data profile

Every node has a unique case-sensitive ID, kind, short title and repository-relative POSIX
target with an optional fragment. Keep IDs permanent. Move the target and update inbound
Markdown links together. Preserve former identifiers in `aliases` on the same node.
For replacement retain the old record and point from the new one with `supersedes`.
Follow incoming replacements to the current record. Never recycle IDs. Use `refines` for
additive evolution. No historical renames or replacements are asserted here.

Store each edge once on the origin. Reverse results are computed. Use canonical IDs on edges.
`depends_on` names prerequisites, `defined_by` locates requirements, `implements` connects
delivery to a requirement and `related_to` provides context including code and deployment
scope. `cases` maps a test ID to named functions in that file. It locates assertions, fixtures
or measurement entry points. Static assertions at file scope can accompany the named case.
`evidence` links to observations and limitations. Reserve `verified_by` for the specific
scope actually proved. Use task references for `introduced_in`, `deprecated_in` and `removed_in`.
Cycle membership supplies shared provenance, scope, dependencies and integration revision.
Current paths resolve in this checkout. Historical revisions in the ledger refer to the
corresponding Git tree and remain immutable.

Decision, implementation, verification and availability are separate optional axes with
values listed in the [schema](schema.json). Omission makes no assertion. Record status only
for the stated scope and revision. Split materially different platform observations into
distinct evidence records. The catalog owns live documentation status. A passing build cannot
establish release support. `gap` explains missing tests or implementation. `review` describes
editorial verification. Actual reports carry method and configuration.

Define decisions using an explicit lowercase HTML anchor on its own line followed by a
level-three heading beginning with the exact ID. Keep the ID when renaming the heading.
In historical records link each indexed destination in the entry and put case names in
inline code on the same line as the corresponding test link.
The six historical manifests have fixed group bounds. New designs can use independent
cycles with the same definition convention. Add their coverage rules separately.

## Check boundaries

The validator checks UTF-8 root Markdown and documentation, local targets, JSON duplicate
keys, version, required fields, types, enums, ID lists, coverage, alias uniqueness, endpoint
existence, named cases and acyclic dependency, refinement and supersession chains.
It compares the index vocabulary with the schema. The PR #2–8 subset is pinned by a digest
of sorted-key JSON and reconciled with task SHAs, unique jobs and execution counts. Append
new runs separately. The tool does not interpret general JSON Schema or retrieve resources.

Use ATX headings, one-line inline links and images with descriptive alternatives, backtick
code spans and matching backtick or tilde fences. Local fragments use lowercase heading text
with letters, marks, digits, underscores and hyphens retained, spaces converted to hyphens
and duplicates numbered from -1. Use UTF-8 percent escaping in Markdown links.
HTTP, HTTPS and mail links receive no network check. Avoid reference links, raw HTML links,
multiline spans, deeply nested delimiters and renderer-specific extensions. Links may ascend
within the repository. Absolute, escaping and symlink paths are rejected. Validate a stable
tree without concurrent writers.

Errors block integration. Warnings invite editorial review of orphans, known gaps and
visuals. The tool checks image alternative presence and Mermaid accessibility fields.
Review meaning, keyboard and print usability, rendering, factual claims, source assertions,
evidence strength and security independently. No embedded example runs during validation.
