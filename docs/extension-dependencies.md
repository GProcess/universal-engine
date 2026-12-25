# Extension Dependencies

Task 054, M05. Optional bounded planning for explicitly selected host
assessments. No loading, activation, authority grant, package installation,
network access or global resolver is introduced.

## Metadata and trust

The existing strict schema 1 declaration remains accepted, with no
dependencies. Schema 2 retains the five fields in their existing order
and appends a mandatory dependency count and exactly that many lines:

```text
schema=2
id=demo.a
version=1.0.0
abi=1.0
sha256=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
dependencies=2
dep=required,demo.b,range,1.0.0,2.0.0
dep=optional,demo.c,exact,1.0.0
```

All lines end in LF. Schema 1 retains the 1024-byte limit. Schema 2 is
limited to 8192 bytes and 16 declarations; identities retain their
255-byte limit. The digest is illustrative. Counts and numeric fields use
the existing canonical uint32 representation. An exact constraint has
one version; a range has a lower inclusive and upper exclusive version
in strictly increasing lexicographic major/minor/patch order. No
automatic semantic-version compatibility is inferred. Unknown kinds or
modes, duplicate targets (even identical), self-dependencies and invalid
ranges are refused. Schema 1 cannot carry dependencies through the typed
factory. The typed constructor owns and sorts dependencies by canonical
identity; declaration order is not semantically significant. The schema
and all normalized dependencies are included in metadata equality and
therefore the existing trust evaluation; changed constraints require
new matching observations and explicit host policy approval.
Cloning copies validated metadata only, never a trust decision.

## Planning

`DependencyPlan::Resolve` borrows a live immutable span of at most
128 host assessments. Duplicate identities and invalid/moved-from
candidates are refused, regardless of trust. Every approved assessment
in the supplied inventory is an explicitly selected root; unapproved
assessments are not selected and cannot satisfy prerequisites. No
automatic choice between versions or removal of an explicitly selected
approved root occurs. An empty approved set yields an empty plan.
Required dependencies of every selected root and its prerequisites must
be satisfied; absent, unapproved or incompatible required targets fail
the entire plan. Unavailable optional targets are diagnosed without
blocking the plan. Required edges must be acyclic. Optional edges are
considered by source identity, then target identity; an edge introducing
a cycle is omitted and diagnosed. The final order is a topological
order, lowest canonical identity first among ready candidates.

```mermaid
flowchart TD
    Input["Explicit host assessments"] --> Unique["Validate and sort identities"]
    Unique --> Required["Select approved candidates and required edges"]
    Required -->|Missing or cycle| Refuse["Failure without partial plan"]
    Required -->|Valid| Optional["Consider optional edges in canonical order"]
    Optional --> Order["Deterministic prerequisites-first order"]
    Order --> Plan["Owned exact metadata, relations, omissions and order"]
```

The plan owns exact metadata snapshots, including ABI declarations,
schema, identity, version, digest and dependency constraints. Edges and
omission diagnostics index the canonical candidate array; an omission
identifies the declaration within its source. Required failure includes
the reason and canonical source/target identities where applicable.
No borrowed pointer is retained. Views are valid only during the
unchanged plan lifetime. The plan is not a loader permit, trust token,
actual ABI negotiation result or operational availability guarantee.
The [native loader](native-extension-loading.md) must preserve the exact
binding and independently enforce current trust and compatibility
before native execution.

The iterative graph uses bounded bitsets and transitive closure, with
worst-case cubic scalar traversal for the required closure and bounded
incremental updates for optional edges. No recursive traversal or
unbounded dependency search. All allocations are RAII-managed and
allocation failure returns ResourceExhausted without publishing a plan.
There are at most 2048 declarations in an inventory.

## Qualification

The native and installed SDK consumer checks strict schema evolution,
exact/range constraints, trust equality, required and optional failures,
transitive and optional cycles, deterministic order under input
permutation, independent ownership, duplicate and moved-from refusal,
and candidate limits. Paired Release timing and allocation workloads
compare a general resolver with a manual equivalent chain-specific
reference (8, 32 and 128 nodes; identical owned metadata and output
storage, setup excluded). Seven samples and no timing threshold.
The allocation executable checks a positive control, matched releases,
bounded allocation counts and injects failure at every observed allocation
site in a representative eight-node plan. Allocation tracking does not
cover every allocator. No loader, confinement or operational activation
claim.

## Installed public declaration reference

Resolve consumes a borrowed assessment sequence and returns an owned deterministic plan or a structured failure. Only approved candidates participate; required missing, incompatible or cyclic dependencies fail, while admissible optional omissions are recorded. Order indices address the plan's candidate inventory, not the input sequence. The plan does not load or activate code. Accessor spans are borrowed; do not retain them after owner destruction or invalidating movement.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### Dependencies.hpp

Include `ue/extension/Dependencies.hpp`; namespace `ue::extension`.

- `inline constexpr std::size_t MaxDependencyCandidates = 128;`
- `enum class EDependencyError { Limit, InvalidCandidate, AmbiguousIdentity, Missing, Unapproved, IncompatibleVersion, Cycle, ResourceExhausted };`

**struct SDependencyFailure**

- `EDependencyError Reason;`
- `std::array<char, MaxExtensionIdBytes + 1> Source{};`
- `std::array<char, MaxExtensionIdBytes + 1> Target{};`

**struct SResolvedDependency**

- `std::size_t Source;`
- `std::size_t Target;`
- `EDependencyKind Kind;`
- `[[nodiscard]] bool operator==(const SResolvedDependency&) const noexcept = default;`

**struct SOmittedDependency**

- `std::size_t Source;`
- `std::size_t Declaration;`
- `EDependencyError Reason;`
- `[[nodiscard]] bool operator==(const SOmittedDependency&) const noexcept = default;`

**class DependencyPlan final**

- `DependencyPlan(const DependencyPlan&) = delete;`
- `DependencyPlan& operator=(const DependencyPlan&) = delete;`
- `DependencyPlan(DependencyPlan&&) noexcept = default;`
- `DependencyPlan& operator=(DependencyPlan&&) noexcept = default;`
- `[[nodiscard]] std::span<const ExtensionMetadata> Candidates() const& noexcept;`
- `std::span<const ExtensionMetadata> Candidates() const&& = delete;`
- `[[nodiscard]] std::span<const SResolvedDependency> Relations() const& noexcept;`
- `std::span<const SResolvedDependency> Relations() const&& = delete;`
- `[[nodiscard]] std::span<const SOmittedDependency> Omitted() const& noexcept;`
- `std::span<const SOmittedDependency> Omitted() const&& = delete;`
- `[[nodiscard]] std::span<const std::size_t> Order() const& noexcept;`
- `std::span<const std::size_t> Order() const&& = delete;`
- `[[nodiscard]] static std::expected<DependencyPlan, SDependencyFailure> Resolve(std::span<const TrustAssessment> assessments) noexcept;`
