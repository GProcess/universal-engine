# Task 120 — Project and workspace contracts

## Approved direction

On 2027-01-01 the maintainer explicitly approved PW-120-01 A and
PW-120-02 A from [Task 119](119-development-toolkit-preflight.md).
Use an owned typed model and bounded strict JSON; explicit local source,
work and output roots, separate read/write authority, owned disposable
staging and refusal when required guarantees are unavailable.
[Task 119 closed](https://github.com/GProcess/universal-engine/pull/174#issuecomment-8281488503)
at `43245ce860ff19b637e7ddf3af2cbf4f0e0191a4`. The [M12 plan](m12-task-plan.md) remains unchanged.

## PW-120-03 — Approved schema and native contract

Option A: generic, deliberately small schema 1 with exact fields:
schema (unsigned integer 1), id (qualified ASCII project identity),
version (canonical three-component uint32 semantic version string),
inputs (array of source-relative file paths), outputs (array of
output-relative file paths). All five fields required, order irrelevant;
empty input/output arrays allowed, no duplicate paths, unknown keys,
implicit defaults, absolute paths, executable commands, environment,
credentials, authority grants or machine-specific root paths.
Work files are selected by later explicitly authorized operations, not
inferred from a manifest. Schema describes intent, never permission.
Do not require every transitive input of a future compiler to be listed;
Task 122/123 independently establish trusted tool/project environment.

Proposed limits: 64 KiB document, depth 3 (root object and arrays, with
scalar leaves), 2048 SAX events, 127 bytes for id, 32 bytes for version,
256 inputs and 256 outputs, 1024 bytes per relative path, 32 components,
127 bytes per component. Apply limits before allocation where feasible;
reject excess during bounded parsing before publishing a value. Limits
are profile bounds, not performance targets. Refuse BOM, comments,
trailing data, embedded NUL, malformed UTF-8, numeric coercion,
duplicate decoded keys (including escaped spellings), unknown schemas,
invalid/overflowing version components and repeated case-folded paths
within each role. No normalization that silently repairs invalid input.

The initial portable relative file path profile uses ASCII letters,
digits, underscore, hyphen and dot; slash is the only separator.
Reject empty components, dot/dot-dot, leading/trailing dots, Windows
reserved device basenames (including extensions), drive/UNC/device
syntax, colon, backslash, controls and whitespace. Compare ASCII
case-insensitively for collision refusal while preserving exact spelling.
Reject any file/directory prefix collision within each role. Native
root paths are separately selected by trusted host code, not JSON.
This conservative profile intentionally excludes Unicode filenames and
spaces in manifest paths; host-selected native roots may support them
when native conversion and identity checks succeed.

Proposed public headers under products/development/include/ue/development:
Project.hpp and Workspace.hpp. Namespace ue::development.
ProjectId is a distinct owned qualified identity, not ExtensionId.
ProjectRelativePath is validated and owns exact text.
ProjectDefinition has a validating typed factory, immutable owned fields,
lvalue-only borrowed views, and explicit moved-from invalidity;
ParseProject accepts a borrowed UTF-8 string and returns an owned
ProjectDefinition or an error. Reuse TResult/std::error_code and SVersion;
no exception crosses the document boundary. Map malformed input,
unsupported schema, limit and allocation failure distinctly. No partial
accepted definition. Typed and serialized creation share validation.
Exact routine signatures may follow coding conventions without weakening
the approved semantics.

Evaluate the existing private SAX patterns in
[Configuration.cpp](../../app/host/Configuration.cpp) and
[DocumentLexical.hpp](../../app/host/DocumentLexical.hpp).
Reuse nlohmann/json 3.12.0 with the exact existing
[hash pin](../../cmake/HostJson.cmake), private to the optional component.
Explicit verified offline header input; no configure-time download.
Do not expose vendor types, change host grammar or make host a dependency.

Option B uses a wider Unicode portable path profile with explicit
normalization/case policy and platform-specific qualification; greater
coverage but more ambiguity and Unicode dependency work. Option C uses
a minimal identity/version-only schema with path declarations deferred;
simpler but insufficient for the planned initial input/output journey
until a reviewed follow-up. A is recommended.

## PW-120-04 — Approved native workspace boundary

Option A: trusted local workspace profile, explicit host-selected three
existing absolute directories with distinct native identities and
non-overlapping ancestry. Source is read-only to mediated operations.
Work and output are private, test-owned disposable directories selected
by the host. Require an explicit host environment policy to establish
stable namespace, trusted ancestors, no concurrent untrusted writers,
no untrusted mounts, and appropriate ownership/ACLs; verify native
properties independently where possible. Callbacks attest external
conditions, not proof by themselves. No implicit current directory,
home directory, broad permission, auto directory creation or chdir.

Proposed Workspace is a move-only RAII owner of native root handles and
their verified identities; no raw handle/path reopening authority
exposed. Separate exact operations for reading declared source inputs,
reading staged work/output, and creating a new file under an explicitly
allowed work/output root. Host authorizes the exact workspace incarnation,
role, relative path, effect and byte budget before each operation and
rechecks immediately before a protected effect. Null/missing policy,
moved-from owner, unsupported guarantees, stale identity and undeclared
output (for output role) refuse. Work destinations are explicitly
selected by the host; no authority derived from manifest membership.
Use synchronous bounded reads and exclusive new-file creation with
bounded bytes, no overwrite, append, rename, publication or recursive
deletion. Parent directories must already exist and be verified.
No implicit retry after an effect. Return phase-aware creation outcomes:
not started, completed, or incomplete/uncertain with cleanup status.
A failed partial write must not become a successful output; preserve a
precise staging receipt for explicit host cleanup, never delete an
unverified replacement path. No atomic durability promise.
Private staging owner is a lifetime/authority boundary, not a sandbox
for arbitrary external processes. No full filesystem transaction.

Linux: start at a trusted native root and walk each directory using
held descriptors, openat with O_DIRECTORY/O_NOFOLLOW/O_CLOEXEC, fstat,
and no-follow regular-file checks, exclusive O_CREAT/O_EXCL for output.
Require stable mount/namespace policy; same st_dev alone does not rule
out bind mounts. Reject multiply linked regular files and special
files; read bounded data through held descriptor. Windows: local fixed
drive paths, no UNC/device/alternate streams; hold and verify every
directory handle without delete sharing, refuse reparse points, verify
native volume/file identity and final path, regular files/single links,
exclusive CREATE_NEW and bounded writes. No reliance on lexical
canonicalization alone. Windows case-sensitive directories or aliases
that cannot be verified are refused. Unsupported native environments
refuse rather than emulate safety. Both profiles assume trusted
administration and protected ancestry; neither promises resistance
to malicious same-user or privileged concurrent mutation. Compare
[checkpoint storage](../../app/host/Checkpoint.cpp) and
[configuration reader](../../app/host/ConfigurationFile.cpp);
reuse patterns, not their domain-specific assumptions.

Option B snapshots source into a host-owned isolated staging tree,
requiring additional copying, identity and consistency guarantees.
Option C implements admission and read-only I/O first, then reviews
exclusive writes separately within Task 120. A is recommended provided
native guarantees are demonstrated; otherwise affected operations refuse.

## Qualification plan

Task 120 implements only approved public contracts after approval.
Test typed/JSON parity, every missing/duplicate/unknown field, UTF-8,
numeric and budget boundaries, escaped aliases, portable paths and
prefix collisions; ownership and moved-from/lvalue-only access.
Native tests use disposable source/work/output roots with independent
outside markers, denied effects, invalid identity, aliases/reparse
points, symlinks, hardlinks, special files, collision and pre-existing
destination; explicit positive controls for each supported facility.
Test exact-size/oversize reads, empty files, partial write/error and
cleanup receipt, no overwrite. Report unavailable native test facilities
rather than silently treating skips as proof. Separate paired validation
timing/allocation measurements against equivalent reference logic,
positive tracking controls, installed independent consumer and existing
full regression/distribution gates as applicable. E02 remains open
until actual qualification; no tool launch or untrusted build in 120.

The maintainer approved PW-120-03 A and PW-120-04 A on 2027-01-01.
The first implementation increment provides the project model, strict JSON
parser and portable path rules. Native Workspace ownership, operations and
native refusal evidence remain outstanding; E02 stays open. Do not treat
manifest acceptance as filesystem admission.

## Native Workspace implementation candidate

The optional Development library now provides move-only Workspace ownership
with selected absolute root chains, distinct native identities, explicit host
attestation and per-effect authorization. Linux walks directory descriptors
without following links, rechecks identities and private staging ownership;
Windows holds directory handles without delete sharing, checks fixed local
drive, final long paths, case-sensitive directory state, identities and
reparse attributes. Both verify regular single-link files, separate declared
source/output roles from host-authorized work, and refuse overwrite. Reads
check native size before reading and never consume data above the authorized
byte budget. Creation owns a receipt before any effect; partial/uncertain
files remain for explicit host review, with no automatic deletion or retry.
The host must attest a stable namespace, trusted ACLs/ancestors and absence
of untrusted concurrent mutation; no general sandbox or durability claim.
Tests cover admission, revocation, outside markers, exact/oversize reads,
exclusive creation, partial-write receipts, moved state, links, Linux FIFO
and stale-root controls. Installed consumer, all-platform native evidence,
allocation/performance and complete regression qualification remain open.

The subsequent candidate refuses further operations on an incarnation after
an incomplete creation; the host reviews the preserved staging receipt and
explicitly admits a fresh workspace. Added exact manifest and path limits,
missing/duplicate field and malformed input cases. Paired valid-input SAX
and DOM reference workloads use identical generated schemas and typed
validation, at 1, 64 and 256 input paths; the DOM reference is not an
alternate security parser. Timing and allocation executables are separate.
