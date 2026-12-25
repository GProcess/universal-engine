# Native Extension Loading

Task 055, M05. Optional header-based C++23 host adapter for Windows x64
and glibc Linux x64. No mandatory core source, dependency, global loader
or activation. Windows links CNG (bcrypt); Linux links OpenSSL Crypto
and the system dynamic loader. Other targets refuse preparation.

## Security boundary

Native code can execute during the OS load, before any ABI query.
Only trusted code may be loaded in-process. The host must independently
establish trustworthy metadata, provenance and an environment covering
the binary's native import closure, existing modules and symbol
interposition, loader configuration and redirection, initialization
code, process integrity and platform-specific protection. Logical
Universal Engine dependencies are distinct from native imports.
The explicit environment policy is trusted host code, not a way to
prove those conditions by returning true. If they cannot be established,
refuse. No sandbox, hostile-process, same-privilege attacker, signature
verification or dependency-closure authentication is claimed.

On Windows the initial adapter uses a normalized local absolute DOS
drive path, no UNC/device paths or alternate streams, a regular disk
file opened with read sharing only and no final reparse point. It
compares the final handle path and rechecks file identity before load.
The host must protect the file's complete path ancestry, drive mapping
and file contents against substitution (including pre-existing writable
mappings), rule out DLL redirection, side-by-side substitution,
preloaded aliases and loader hooks, and establish trust of native
imports. The file handle denies concurrent write/delete opens and is
retained through the load. This is conditional on those effective host
protections; a writable directory or an unverified environment is not
safe just because the handle opened. LoadLibraryExW uses only
LOAD_LIBRARY_SEARCH_SYSTEM32, without changing global DLL search settings.
The loaded module's reported path/file identity and query address
ownership are checked after load for diagnostics, not prevention.
See [Microsoft LoadLibraryExW](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-loadlibraryexw)
and [DLL search order](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-search-order).

On Linux the adapter copies a selected regular file (no final symlink)
to a private memfd, seals it against write, growth, shrink and seal
changes, verifies the seals and /proc/self/fd identity, and hashes
the sealed bytes with OpenSSL EVP SHA-256. It retains the descriptor
so the loader path cannot be reused by this adapter. It checks the
seals and identity again before dlopen with RTLD_NOW | RTLD_LOCAL.
The host must establish trusted procfs, process and native import
environment, including ELF search paths, preloads, audit hooks and
dynamic-linker behavior. These flags do not authenticate imports.
There is no fallback to the mutable source. Loaded link-map file
identity and symbol ownership are checked after load.
See [memfd_create](https://man7.org/linux/man-pages/man2/memfd_create.2.html)
and [dlopen](https://man7.org/linux/man-pages/man3/dlopen.3.html).

## Contract

`NativeLoader` consumes an owned dependency plan; only the next
prerequisites-first candidate is eligible. It cannot be copied or
moved. Host use is serialized, callbacks synchronous and non-reentrant.
Preparation requires an environment policy and known declared ABI,
then verifies protected bytes against the exact candidate digest.
Prepared artifacts are move-only, own metadata and native file
resources, and have no public loading operation or raw handle.
Preparation does not execute extension code.

Load consumes the preparation, checks exact association to the next
candidate, requires current environment approval, re-evaluates trust
using actual digest and independent host-observed metadata, and checks
protection again. Only then may the native OS loader execute.
The canonical symbol must belong to the loaded module. Negotiation uses
only known ABI versions declared in the metadata. Success advances the
plan cursor and returns move-only logical module ownership with exact
metadata and validated ABI descriptor by value. No raw function pointer
escapes. No automatic authority, activation or publication.

```mermaid
flowchart TD
    Plan["Owned dependency plan"] --> Prepare["Prepare protected artifact"]
    Prepare --> Hash["SHA-256 of protected bytes"]
    Hash --> Check["Exact candidate / current policy / protection"]
    Check -->|Refused| NoCode["No native load attempted"]
    Check -->|Approved| Reserve["Reserve retention budget"]
    Reserve --> Load["Native OS load may execute code"]
    Load --> Symbol["Check module and symbol ownership"]
    Symbol --> ABI["Negotiate declared known ABI"]
    ABI --> Success["Loaded module, not activated"]
    Load -->|Failure| Retain["Retain resources; session failed"]
    Symbol -->|Failure| Retain
    ABI -->|Failure| Retain
```

Preparation is limited to 16 MiB per artifact. Before each actual OS
load attempt the host-linked adapter reserves one of 128 lifetime
attempt slots and a total 256 MiB protected-content budget across its
loader instances. These are bounds on retained artifacts, not arbitrary
native code's allocations or OS imports. There is no general shared
state guarantee between separate DSOs each linking their own copy.
The adapter is intended to be linked once in the trusted host.
Before a load attempt, destruction releases preparation resources.
After an attempt, it retains the protected file and attempt slot until
process exit, including failure. The separate [lifetime adapter](extension-lifetime.md)
can release a successful activated module's OS reference only after
controlled producer release and an explicit safety attestation.
Load-only and uncertain attempts retain their references. No arbitrary
unloading or reuse of protected path identities. A failed attempted load
poisons the session; no retry or rollback of native effects.
Earlier successes remain loaded until explicit controlled removal.
Diagnostics identify phase,
reason, native error domain/code or bounded dynamic-loader text, and
ABI details where applicable. NativeCodeMayHaveRun is conservative.

## Qualification

The native and installed SDK consumer build separate C shared-library
fixtures (valid, absent query, invalid ABI). CMake computes independent
SHA-256 values before execution. The fresh test process uses a controlled
build environment, not a general production trust policy. A load-time
marker distinguishes pre-execution refusals from attempted loads.
Tests cover missing policy, wrong digest, unsupported ABI, changed
observations, candidate mismatch, dependency ordering, moved-from
module, protected-file substitution, missing symbol, invalid ABI and
failed-session refusal. On Windows a write open while prepared must
fail; on Linux a changed source must not affect the sealed bytes.
An invalid non-executable file exercises native loader failure and its
error domain. Resource limits include oversized files and independent
reservation tests. No arbitrary untrusted executable is executed.
Paired timing compares seven preparations and loads of known fixtures
with distinct paths against a manually orchestrated single-candidate
reference using the same protected platform primitives and owned
storage, setup outside the samples. Preparation and load/ABI are
measured separately. A separate allocation-tracking executable checks
a positive control, balanced tracked C++ allocations/releases and a
bounded overhead against the reference. Both paths verify descriptors
and actual load markers. This reference does not implement a general
multi-candidate session. No timing threshold, general loader
performance or native allocation guarantee; native APIs and OpenSSL
allocators are not exhaustively intercepted.

## Installed public declaration reference

The load phases separate selection, environment, preparation, integrity, trust,
retention, native loading, symbol and ABI checks. NativeCodeMayHaveRun is
conservative for load/symbol/ABI phases. Preparation pins and verifies the
selected artifact; successful loading negotiates ABI but does not initialize an
instance. A PreparedNativeArtifact is consumed by LoadNext, and native
retention is bounded. Keep the loader, loaded module and borrowed metadata
stable; destruction is not automatic proof of safe unload. Platform-specific
implementation names in namespace detail are not supported public entry points.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### NativeLoadTypes.hpp

Include `ue/extension/NativeLoadTypes.hpp`; namespace `ue::extension`.

- `inline constexpr std::size_t MaxNativeArtifactBytes = 16 * 1024 * 1024;`
- `inline constexpr std::size_t MaxNativeRetainedAttempts = 128;`
- `inline constexpr std::size_t MaxNativeRetainedBytes = 256 * 1024 * 1024;`
- `enum class ENativeLoadPhase { Selection, Environment, Preparation, Integrity, Trust, Retention, Load, Symbol, Abi };`
- `enum class ENativeLoadReason { NoNextCandidate, InvalidCandidate, Busy, SessionFailed, CandidateMismatch, EnvironmentRefused, UnsupportedPlatform, UnsupportedAbi, InvalidPath, ProtectionUnavailable, ArtifactLimit, NativeFailure, DigestMismatch, TrustRefused, ResourceExhausted, RetentionLimit, ForeignModule, MissingSymbol, ForeignSymbol, AbiFailure };`
- `enum class ENativeErrorDomain { None, Win32, NtStatus, Posix, OpenSsl, DynamicLoader };`

**struct SNativeLoadFailure**

- `ENativeLoadPhase Phase;`
- `ENativeLoadReason Reason;`
- `ENativeErrorDomain Domain = ENativeErrorDomain::None;`
- `std::uint64_t NativeCode = 0;`
- `std::array<char, 256> Diagnostic{};`
- `std::optional<abi::SAbiFailure> AbiFailure;`
- `[[nodiscard]] bool NativeCodeMayHaveRun() const noexcept;`

**Namespace declarations (continued)**

- `enum class ENativeEnvironmentStage { Prepare, Load };`
- `using NativeEnvironmentOperation = bool (*)(ENativeEnvironmentStage, const ExtensionMetadata&, const std::filesystem::path&, void*) noexcept;`

**struct SNativeEnvironmentPolicy**

- `NativeEnvironmentOperation Evaluate = nullptr;`
- `void* Context = nullptr;`

### NativeLoader.hpp

Include `ue/extension/NativeLoader.hpp`; namespace `ue::extension`.


**class PreparedNativeArtifact final**

- `PreparedNativeArtifact(const PreparedNativeArtifact&) = delete;`
- `PreparedNativeArtifact& operator=(const PreparedNativeArtifact&) = delete;`
- `PreparedNativeArtifact(PreparedNativeArtifact&&) noexcept = default;`
- `PreparedNativeArtifact& operator=(PreparedNativeArtifact&&) noexcept = default;`
- `[[nodiscard]] bool HasValue() const noexcept;`
- `[[nodiscard]] const ExtensionMetadata& Metadata() const& noexcept;`
- `const ExtensionMetadata& Metadata() const&& = delete;`

**class LoadedNativeModule final**

- `LoadedNativeModule(const LoadedNativeModule&) = delete;`
- `LoadedNativeModule& operator=(const LoadedNativeModule&) = delete;`
- `LoadedNativeModule(LoadedNativeModule&&) noexcept = default;`
- `LoadedNativeModule& operator=(LoadedNativeModule&&) noexcept = default;`
- `[[nodiscard]] bool HasValue() const noexcept;`
- `[[nodiscard]] const ExtensionMetadata& Metadata() const& noexcept;`
- `const ExtensionMetadata& Metadata() const&& = delete;`
- `[[nodiscard]] std::optional<ue_abi_extension_descriptor> Descriptor() const noexcept;`

**class NativeLoader final**

- `explicit NativeLoader(DependencyPlan plan) noexcept;`
- `NativeLoader(const NativeLoader&) = delete;`
- `NativeLoader& operator=(const NativeLoader&) = delete;`
- `NativeLoader(NativeLoader&&) = delete;`
- `NativeLoader& operator=(NativeLoader&&) = delete;`
- `[[nodiscard]] std::size_t LoadedCount() const noexcept;`
- `[[nodiscard]] const ExtensionMetadata* NextCandidate() const& noexcept;`
- `const ExtensionMetadata* NextCandidate() const&& = delete;`
- `[[nodiscard]] std::expected<PreparedNativeArtifact, SNativeLoadFailure> PrepareNext(const std::filesystem::path& path, SNativeEnvironmentPolicy environment) noexcept;`
- `[[nodiscard]] std::expected<LoadedNativeModule, SNativeLoadFailure> LoadNext(PreparedNativeArtifact prepared, const ExtensionMetadata& observed, STrustPolicy trust, SNativeEnvironmentPolicy environment) noexcept;`
