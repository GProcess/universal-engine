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
