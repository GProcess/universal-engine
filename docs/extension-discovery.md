# Extension Discovery, Metadata and Trust

Task 053, M05. Discovery is optional and does not execute extension code.
No loader, directory scanner, registry, network request, automatic
installation, activation, dependency resolution or authority grant is
introduced. The host chooses each candidate and provides the bytes to
analyze. The ordinary C++ core does not require the C compiler for this
mechanism.

## Metadata contract

`ue/extension/Metadata.hpp` provides a format-independent owned
`ExtensionMetadata` value. The typed factory validates a schema number,
canonical existing ExtensionId, SVersion, ordered nonempty distinct ABI
version list, and a declared artifact SHA-256. The initial limits are
255 identity bytes and eight ABI entries. Major zero is not a valid
declared ABI version; other unknown versions may be declared, but are
not thereby supported by the host. A declared digest is not a measured
digest or evidence of authenticity. Contribution declarations, dependency
constraints are now supported by [schema 2 and dependency planning](extension-dependencies.md).
The following schema 1 declaration remains unchanged.

The first external declaration is a deliberately small, canonical ASCII
format, not a universal manifest. `DiscoverExtension` accepts a
caller-owned readable byte view of at most 1024 bytes:

```text
schema=1
id=demo.native_extension
version=3.2.1
abi=1.0,2.1
sha256=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
```

All five lines are required, in that order, each terminated by LF
(including the last). No blank lines, CRLF, comments, whitespace,
unknown fields, duplicate fields, aliases, escape sequences, trailing
data or byte-order mark. Numeric components are canonical unsigned
decimal uint32 values without leading zeros except zero itself. The
digest is exactly 64 lowercase hexadecimal digits. The ID follows the
existing qualified identity contract. Repeated ABI versions, empty
lists, invalid numeric components, unsupported schema and excessive
input are rejected. The example digest is illustrative, not the digest
of a real extension.

The typed value owns the identifier, fixed-size ABI and digest storage,
and (for schema 2) bounded dependency declarations. Its lvalue-only views are valid while the owner is live and
unchanged. Moving invalidates the source as an admissible candidate.
The parser does not retain the input, and checks all declared limits
before allocating the identifier. Allocation failure is translated to
a metadata error. A caller must still supply a valid readable byte
view; no arbitrary pointer validation is provided.

## Trust contract

`ue/extension/Trust.hpp` evaluates an exact candidate snapshot against
independently established host observations. The host supplies observed
metadata and observed artifact SHA-256 (both borrowed), and an explicit
host-owned synchronous noexcept policy with optional borrowed context.
The policy is invoked only after complete metadata equality, including
the ABI preference order and normalized dependency declarations, and exact matching of the observed digest to
the declared digest. Observations must be independently established by
trusted host code; this adapter does not read or hash files or verify
signatures, and cannot prove that the caller's evidence is truthful.
The host can incorporate authenticated provenance, signatures or local
allowlists in its policy; no particular PKI or cryptographic provider
is required here. The declared and observed digest alone do not imply
approval.

```mermaid
flowchart TD
    Input["Selected declaration bytes"] --> Parse["Bounded parse and validation"]
    Parse -->|Invalid| Reject["Metadata error"]
    Parse -->|Valid| Candidate["Owned metadata"]
    Evidence["Independent host observations"] --> Match["Exact candidate / evidence match"]
    Candidate --> Match
    Match -->|Missing or mismatch| Refuse["Undetermined or Denied"]
    Match -->|Match| Policy["Explicit host policy"]
    Policy -->|Approved| Record["Owned assessment of exact candidate"]
    Policy -->|Denied or Undetermined| Refuse
    Record -.-> Future["Preserve binding through native loading"]
```

Missing candidate, evidence or policy yields Undetermined; contradictory
metadata or artifact evidence yields Denied. Invalid policy decisions
fail closed. The result retains an owned candidate and a decision/reason,
not a borrowed pointer to evidence or policy. It identifies exactly the
metadata and digest evaluated; the other evidence used by a host policy
is not persisted by this adapter. Moving the result invalidates its
source approval. Only Approved is an affirmative policy outcome.
No result permits loading by path, assigns engine authority, establishes
confinement, or guarantees that evidence remains current. The [native loader](native-extension-loading.md)
must preserve the actual content binding through loading, including prevention
of replacement between verification and execution. If it cannot do so,
native loading must be refused. Trust is distinct from ABI compatibility
and dependency satisfaction. Host policy code must already be trusted;
no extension-supplied policy may be executed as discovery.

## Qualification

The same C++ consumer is built natively and from the installed SDK,
without linking any extension producer. It exercises valid owned
metadata, input lifetime, size and cardinality boundaries, duplicate
and malformed fields, numeric overflow, exact identity/version/ABI
and digest association, missing evidence/policy, invalid decisions,
and moved-from refusal. Policy invocation counts demonstrate that
preconditions are checked before calling host policy. The mechanism
contains no native load or extension query operation. Tests do not
establish cryptographic authenticity or actual loader protection.

Paired benchmarks use the same declaration parser and compare manual
evidence/policy validation to the owned assessment path with successful,
mismatched and missing evidence. Host observation setup is outside the
measured operation. Each operation includes discovery, validation and
release of the candidate. Timing uses seven samples and no threshold;
allocation instrumentation checks at most one C++ allocation for the
owned identifier per discovery, with matching releases and a positive
control. This comparison does not isolate parser cost or intercept all
allocators. No native module loading or filesystem hashing is measured.

## Installed public declaration reference

Metadata discovery validates bounded canonical text and owns the parsed
identity, version, ABI list, digest and declared dependencies. Exact
constraints use the lower version; ranges are lower-inclusive and
upper-exclusive. CompareVersions compares the complete numeric triple. Metadata
cloning has explicit allocation failure. TrustAssessment evaluates
independently observed metadata and artifact digest plus a host policy;
matching metadata, origin and a digest alone do not authenticate a producer.
Absent or invalid evidence/policy is not approval. Borrowed strings and spans
require live stable owners.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### Metadata.hpp

Include `ue/extension/Metadata.hpp`; namespace `ue::extension`.

- `inline constexpr std::uint32_t MetadataSchemaV1 = 1;`
- `inline constexpr std::size_t MaxMetadataBytes = 1024;`
- `inline constexpr std::size_t MaxExtensionIdBytes = 255;`
- `inline constexpr std::size_t MaxAbiVersions = 8;`
- `inline constexpr std::size_t Sha256HexBytes = 64;`
- `inline constexpr std::uint32_t MetadataSchemaV2 = 2;`
- `inline constexpr std::size_t MaxDependencyMetadataBytes = 8192;`
- `inline constexpr std::size_t MaxExtensionDependencies = 16;`
- `enum class EDependencyKind { Required, Optional };`
- `enum class EVersionConstraint { Exact, Range };`
- `[[nodiscard]] constexpr int CompareVersions(SVersion a, SVersion b) noexcept;`

**struct SVersionConstraint**

- `EVersionConstraint Kind = EVersionConstraint::Exact;`
- `SVersion Lower{};`
- `SVersion Upper{};`
- `[[nodiscard]] constexpr bool IsValid() const noexcept;`
- `[[nodiscard]] constexpr bool Accepts(SVersion version) const noexcept;`
- `[[nodiscard]] constexpr bool operator==(const SVersionConstraint& other) const noexcept;`

**struct SDependencyDeclaration**

- `std::string_view Id;`
- `EDependencyKind Kind;`
- `SVersionConstraint Constraint;`

**struct SExtensionDependency**

- `information::ExtensionId Id;`
- `EDependencyKind Kind;`
- `SVersionConstraint Constraint;`
- `[[nodiscard]] bool operator==(const SExtensionDependency&) const noexcept = default;`

**Namespace declarations (continued)**

- `enum class EMetadataError { SizeLimit, Malformed, UnsupportedSchema, InvalidIdentity, InvalidAbiVersions, InvalidDigest, ResourceExhausted, InvalidDependencies };`
- `[[nodiscard]] constexpr bool IsSha256Hex(std::string_view value) noexcept;`

**class ExtensionMetadata final**

- `ExtensionMetadata(const ExtensionMetadata&) = delete;`
- `ExtensionMetadata& operator=(const ExtensionMetadata&) = delete;`
- `ExtensionMetadata(ExtensionMetadata&&) noexcept = default;`
- `ExtensionMetadata& operator=(ExtensionMetadata&&) noexcept = default;`
- `[[nodiscard]] static std::expected<ExtensionMetadata, EMetadataError> Create(std::uint32_t schema, std::string_view id, SVersion version, std::span<const abi::SAbiVersion> versions, std::string_view digest) noexcept;`
- `[[nodiscard]] static std::expected<ExtensionMetadata, EMetadataError> Create(std::uint32_t schema, std::string_view id, SVersion version, std::span<const abi::SAbiVersion> versions, std::string_view digest, std::span<const SDependencyDeclaration> dependencies) noexcept;`
- `[[nodiscard]] bool HasValue() const noexcept;`
- `[[nodiscard]] std::uint32_t Schema() const noexcept;`
- `[[nodiscard]] const information::ExtensionId& Id() const& noexcept;`
- `const information::ExtensionId& Id() const&& = delete;`
- `[[nodiscard]] SVersion Version() const noexcept;`
- `[[nodiscard]] std::span<const abi::SAbiVersion> AbiVersions() const& noexcept;`
- `std::span<const abi::SAbiVersion> AbiVersions() const&& = delete;`
- `[[nodiscard]] std::string_view DeclaredSha256() const& noexcept;`
- `std::string_view DeclaredSha256() const&& = delete;`
- `[[nodiscard]] std::span<const SExtensionDependency> Dependencies() const& noexcept;`
- `std::span<const SExtensionDependency> Dependencies() const&& = delete;`
- `[[nodiscard]] std::expected<ExtensionMetadata, EMetadataError> Clone() const noexcept;`
- `[[nodiscard]] bool Matches(const ExtensionMetadata& other) const noexcept;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline std::expected<ExtensionMetadata, EMetadataError> DiscoverExtension(std::string_view text) noexcept;`

### Trust.hpp

Include `ue/extension/Trust.hpp`; namespace `ue::extension`.

- `enum class ETrustDecision { Approved, Denied, Undetermined };`
- `enum class ETrustReason { PolicyDecision, InvalidCandidate, MissingEvidence, MetadataMismatch, ArtifactMismatch, MissingPolicy, InvalidPolicyDecision };`

**struct SHostEvidence**

- `const ExtensionMetadata* ObservedMetadata = nullptr;`
- `std::string_view ObservedSha256;`

**Namespace declarations (continued)**

- `using TrustPolicyOperation = ETrustDecision (*)(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept;`

**struct STrustPolicy**

- `TrustPolicyOperation Evaluate = nullptr;`
- `void* Context = nullptr;`

**class TrustAssessment final**

- `TrustAssessment(const TrustAssessment&) = delete;`
- `TrustAssessment& operator=(const TrustAssessment&) = delete;`
- `TrustAssessment(TrustAssessment&&) noexcept = default;`
- `TrustAssessment& operator=(TrustAssessment&&) noexcept = default;`
- `[[nodiscard]] static TrustAssessment Evaluate(ExtensionMetadata candidate, const SHostEvidence& evidence, STrustPolicy policy = {}) noexcept;`
- `[[nodiscard]] const ExtensionMetadata& Candidate() const& noexcept;`
- `const ExtensionMetadata& Candidate() const&& = delete;`
- `[[nodiscard]] ETrustDecision Decision() const noexcept;`
- `[[nodiscard]] ETrustReason Reason() const noexcept;`
- `[[nodiscard]] bool IsApproved() const noexcept;`
