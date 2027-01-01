# Task 121 — Toolkit foundation

## Approved direction

On 2027-01-01 the maintainer explicitly approved TK-121-01 A and
TK-121-02 A from [Task 119](119-development-toolkit-preflight.md):
optional independently consumable C++23 library with no reverse Engine
dependency, vetted provider-backed SHA-256 with explicit optional
dependency. The [M12 plan](m12-task-plan.md) remains unchanged.

## TK-121-03 — Approved component and utility contract

Option A: one optional static library target ue_toolkit, alias/export
ue::toolkit; source and public headers under products/toolkit/src and
products/toolkit/include/ue/toolkit. Namespace ue::toolkit, separate
UniversalToolkit CMake package, default-off UE_BUILD_TOOLKIT.
Development project/workspace contract library is separately optional
(default-off UE_BUILD_DEVELOPMENT, ue_development, ue::development,
UniversalDevelopment package) under products/development; no CLI yet.
Both consume ue::core; neither requires the other during Tasks 120/121.
Later integration can use both without imposing either on Engine.
Keep the governance directory development/ distinct from the product.
Install opt-in components with separate exports and explicit header
inventories; no files under the existing unconditional root include/
install rule. Retain the old Engine package and exact release selection.
New packages use the same release identity, not independent versions.
A minimal Engine configure/build/install and its existing consumer must
not discover JSON/Crypto or new products merely because sources exist.
Verify enabled/disabled combinations, separate staged SDK consumers,
relocation and missing dependency refusal. Exact future archive profile
membership remains Task 129; no official distribution expansion here.

Initial useful public utility families, no generic framework:
- Text.hpp: allocation-free strict UTF-8 validation of bytes (reject
  overlong encodings, surrogates, invalid continuation and values above
  U+10FFFF), with embedded NUL policy explicit at consuming boundary.
- Path.hpp: pure portable component and relative-file-path validation
  returning error, not absolute-path resolution, file access or trust.
  Share the pure lexical rules proposed in
  [Task 120](120-project-workspace-contracts.md) through a small private
  inline implementation source where justified; both targets compile
  independently and expose only their own public contracts.
- File.hpp: bounded read from an already admitted caller-owned readable
  source via explicit span-based callback, no raw path open, no ownership
  transfer; enforce caller byte limit before growing, read at most one
  extra byte to distinguish exact limit from excess, no partial success.
  Callback returns count or error, zero means permanent EOF, count
  greater than offered span refuses; no repeated read after EOF/error.
  Do not claim callback trust or deadline enforcement.
- Diagnostic.hpp: owned bounded diagnostic with severity (information,
  warning, error), error code, message bytes and explicit truncation
  flag; no log sink, formatting engine, ambient state or telemetry.
  Caller-selected cap up to 4096 bytes; truncation at a UTF-8 boundary,
  malformed UTF-8 refused; never treat diagnostic text as a command.
- Result handling: reuse ue::TResult and native error codes, no parallel
  result type or gratuitous wrapper. Translate allocation failure at
  allocating boundaries and preserve underlying errors when available.
  Introduce additional helpers only with a demonstrated caller.
- Integrity.hpp: the digest contract below.

Option B uses predominantly header-only utilities and a small compiled
crypto backend, raising repeated compile cost and exposing details.
Option C splits independent utility targets, adding export/install
coordination. A is recommended; future separation is possible without
changing the existing mandatory Engine.

## TK-121-04 — Approved integrity API and provider

Option A: fixed 32-byte Sha256Digest value, strict lowercase 64-digit
hex parse and formatting without dynamic allocation. Sha256Hasher is a
move-only RAII owner with explicit Create, Update(span of const byte)
and consuming Finish; destructor releases provider resources without
completing an unfinished digest. One-shot ComputeSha256 wraps the same
state machine. Empty input valid, repeated empty updates valid, use
checked cumulative byte count, reject SHA-256 length overflow (maximum
2^61-1 bytes); split provider update calls to native size limits.
Update or Finish failure invalidates state; moved-from and completed
objects refuse subsequent operations. No digest exposed on failure,
no weak fallback, no signature/authentication or file-identity claim.
Callers hash bytes already admitted; file snapshot/loading must retain
their own stronger trust, identity and race guarantees.

Windows: CNG BCrypt SHA-256 with RAII handles and explicit error mapping.
Linux: OpenSSL Crypto EVP SHA-256 with private context and explicit
return checks; qualify exact existing authenticated-source
[OpenSSL 3.5.10 pin](../../.github/scripts/openssl_artifact.py)
and runtime identity, not an arbitrary untested range. Preserve
provider source/license notices and runtime dependency compatibility.
Static library export must correctly express link-only dependencies;
only explicit Toolkit consumption resolves Crypto on Linux. No OpenSSL
requirement for disabled Toolkit or Engine-only consumers. Missing or
unqualified provider refuses enabled configuration/operation.
Review [existing Windows hashing](../../include/ue/extension/detail/NativeLoaderWindows.hpp)
and [Linux hashing](../../include/ue/extension/detail/NativeLoaderLinux.hpp)
as implementation references. Do not change their pinned-image trust
semantics or refactor them during 121. No automatic provider download,
configuration change, new cryptographic implementation or global
provider state manipulation.

Option B offers one-shot byte-span hashing only; easier implementation
but large files would require buffering or a new API. Option C offers
incremental hashing through an explicit external executable; higher
startup, identity and resource cost. A is recommended.

## Qualification plan

Test pure text and path positive, negative, boundary, locale-independent
and allocation-free behavior; shared lexical contract parity.
Bounded reader exact limit, EOF, oversized and misbehaving callback,
propagated native error and allocation failure; verify read counts.
Diagnostics severity, UTF-8, truncation boundary, invalid inputs,
ownership and allocation errors. SHA-256 known answers for empty, abc,
multi-block and partitioned input, strict hex round trips, empty
updates, move-only compile-time constraints, invalid/moved/finished
state, provider failure injection and cleanup. No claim of
cryptographic authentication or constant-time secret comparison.
Compare direct provider with wrapper under equivalent input and
setup/operation boundaries, small and multi-chunk workloads, separate
timing/allocation executables, multiple samples and positive tracking
controls. Test installed consumer on MSVC/GCC/Clang, optional build
matrix and existing full native/distribution gates. E03 remains open
until actual qualification. No project execution, new CLI or publication.

The maintainer approved TK-121-03 A and TK-121-04 A on 2027-01-01.
The first implementation increment introduces optional library/package targets
and utility/provider implementations. The exact Linux 3.5.10 provider must
be separately provisioned; the existing Ubuntu provider qualification does
not establish that version. No fallback to a different provider is approved.
E03 remains open until the actual native, allocation, timing and installed
qualification evidence is complete. No new distribution profile is published.

## Expanded qualification candidate

The initial Linux GCC and Clang optional-product runs passed after the
GnuPG status encoding correction; Windows CNG requires Win32 base types
before bcrypt declarations. The reference formatter's include-order change
was corrected using the existing native loader's separated include pattern.
The candidate adds exact CTest inventories, separate product sanitizer
configurations, positive C++ allocation controls and injected allocation
failure checks, and paired direct-provider versus Toolkit SHA-256 timing and
allocation workloads. Linux observes the actual resolved Crypto runtime
path and digest against the authenticated local build. Native provider
failure injection and full independent product evidence remain open.
No claim that C++ allocation tracking counts provider-internal allocations.

The subsequent candidate builds a test-only copy of Integrity.cpp with
controlled native-call failures at provider/context acquisition,
initialization (Linux), update and finalization boundaries. All uninjected
calls use the actual provider; counters verify successful native cleanup.
The installed Toolkit library has no hooks. This simulates provider return
failures rather than claiming real provider malfunction or OOM.
