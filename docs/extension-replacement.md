# Controlled Extension Replacement

Task 059, M05. Optional C++23 host facade
`ue/extension/NativeReplacement.hpp`. Reuses the existing native C
interfaces, exact trust checks, immutable dependency planning,
activation, M03 publication/invocation and Task 058 lifetime adapter.
No new ABI, mandatory dependency, global registry, or state migration.

## Scope and generations

```mermaid
flowchart TD
    O["Original: private coordinator and catalog"] --> F["Operational facade"]
    C["Candidate: distinct private coordinator and catalog"] --> K["Compatibility and fresh admission"]
    O --> K
    K --> Q["Quiesce original"]
    Q --> S["Switch facade selection"]
    S --> F
    Q --> R["Deferred original retirement"]
```

The facade owns at most two nonmovable generation contexts. The
original and candidate use the same logical extension ID, different
declared extension versions and different verified artifact digests.
The caller explicitly selects the metadata and generation; no implicit
latest-version policy or version ordering is imposed. The initial
profile refuses all declared dependencies, including optional ones,
and resolves each single-extension plan independently. No graph
replacement, dependent migration or arbitrary multi-extension
substitution is supported.

Prepare receives exact declared metadata, independently observed
metadata/digest, an artifact path, canonical host contracts, a trust
policy, native environment policy, activation authorization and
publication authorization. Admission precedes loader execution, and
the existing protected loader verifies the actual artifact digest
and repeats applicable trust/environment checks. Native activation
and publication independently recheck the relevant authorization.
All external callbacks are trusted, synchronous and subject to their
existing stability contracts. The host must establish the actual
native import and environment conditions; private publication is
not isolation or prevention of arbitrary native side effects.

The original becomes operational only after complete activation and
publication. A candidate is stored privately, with no public catalog
or coordinator accessor. A failed initial admission/planning or
allocation before context ownership may be retried. Once a context
is owned, its exact generation slot is consumed; failure leaves the
context available for explicit safe cleanup where applicable. No
automatic retry, replacement chaining or revival of an old context.

## Compatibility and cutover

```mermaid
stateDiagram-v2
    [*] --> Empty
    Empty --> Original: complete original preparation
    Original --> Original: private candidate preparation or refusal
    Original --> Candidate: compatible authorized cutover
    Original --> Empty: explicit withdrawal
    Candidate --> Empty: explicit withdrawal
```

All operational calls are covered by one nonblocking facade gate.
The individual contexts retain their existing coordinator-wide
exclusion. Reentrant or overlapping facade operations return Busy
without modifying admission or waiting. Current is an atomic
observational generation label, not a reservation or permission
to bypass the gate.

Switch requires both exact private contexts to be completely prepared
and Active, and the original to be the currently operational
generation. A fresh candidate trust and authorization check precedes
compatibility validation. The first profile conservatively requires
the same complete contribution key set (identity and contribution
version) and kinds; it does not accept additional or missing keys.
Existing M03 explicit resolution must find each expected key as
directly compatible, with stable canonical signature, conditions
and declarations. Unknown or unsupported compatibility and unsatisfied
mandatory properties are refused. Structural similarity or matching
names alone is not sufficient. No producer callback or authority
grant is created by comparison.

After validation, NativeLifetime performs fresh original trust and
authorization, stages its replacement catalog, and atomically closes
original admission. Any failure before successful withdrawal leaves
the original operational and the candidate private. Once withdrawal
succeeds, a noexcept atomic generation selection is the only remaining
step; no allocation or callback intervenes. New facade resolutions
cannot observe a partially switched or double-published scope.
Current may still report the original during a guarded call; it is
not an independently invocable handle.

## References, invocation and authority

Acquire uses existing M03 exact-key resolution for the operational
catalog and returns a move-only tracked ContributionLease with an
observational generation label. Custom property assessment callbacks
are not exposed by this profile, because they could retain untracked
private registrations. No raw enumeration or candidate lease is exposed.
Keep the facade, lease and canonical host definitions alive for
applicable borrowers and calls. An old binding never changes its
descriptor association: after switching, the candidate publication
refuses it, regardless of which evidence is passed. Old lease storage
remains valid; leases continue to defer old retirement.

Invoke and InvokeProtected forward only to the current publication
under the facade gate. Each call independently supplies exact evidence,
trust and admission; protected calls must additionally supply explicit
M03 effect bindings and authority scope. An old effect mapping tied to
an old descriptor is not valid for a new binding. Grants are not copied,
reissued or inherited by the replacement adapter. The caller must
explicitly choose valid host operations and grants. A producer-owned
callback remains protected for the entire invocation including its
return. The candidate may change behavior within the compatible
contract but cannot rely on arbitrary cross-generation pointer/state
transfer.

## Retirement and failure

```mermaid
flowchart LR
    S["Candidate operational"] --> R["FinishInactive original"]
    R -->|Outstanding leases| D["Deferred: keep old storage"]
    D --> R
    R -->|Safe native release| T["Retired"]
    R -->|Uncertain native failure| F["RemovalFailed: retain"]
    F --> S
```

After successful switch, FinishInactive uses NativeLifetime for the
original and cannot withdraw the current generation. Existing leases
defer Finish, and native unloading retains the exact Task 058 policy
and limits. Native release failure is terminal for the old instance;
it does not reverse the selected generation. Candidate preparation
failure or compatibility refusal can be followed by explicit
FinishInactive of a loaded/active candidate. Failed or uncertain
load/activation attempts retain their resources according to existing
contracts; no generic cleanup or rollback is inferred. WithdrawCurrent
explicitly closes the selected service without selecting another
generation, after which FinishInactive can retire it. Destruction does
not call native cleanup, and the host should explicitly retire contexts
when applicable. Native retained-file, byte and attempt limits remain
unchanged.

## Qualification

Independent C producer builds supply different behavior with the
same contracts, missing contributions, differing contribution versions,
failed activation, malformed descriptions and failed old release.
Tests verify digest and environment refusal, private preparation,
exact key and canonical contract mismatch, separate trust/admission,
old/new outputs, stale binding and effect mapping refusal, explicit
new authority, tracked leases and delayed release, callback concurrency
and reentrancy with latches, cleanup and post-switch retirement failure.
The qualified representative scenario has no state migration.

Separate Release timing and allocation executables compare seven
cutovers to an independently orchestrated fixed-fixture reference
using the same M03 compatibility and Task 058 withdrawal, with
preparation and subsequent retirement outside measurements. The
reference uses local borrowed catalog views; both paths retain OS
references for benchmark cleanup. Validate generation selection and
actual invocation output outside the measured interval. Releases may
include storage allocated during setup; report allocations and frees
separately. Positive allocation control and failure injection at
each observed cutover allocation verify unchanged original admission
and later explicit retry. The measurements are not production
performance guarantees, and no global native safety proof is claimed.
Full optional configurations, sanitizers, installed SDK and independent
pre/post distribution qualification remain required.

## Installed public declaration reference

The replacement facade owns two independent single-extension contexts. Prepare
keeps candidate publication private; Switch selects the candidate only after
compatibility and explicit current evidence checks. Acquired leases retain
their generation; no implicit retry, revival, state migration or rollback is
provided. WithdrawCurrent and FinishInactive are explicit lifetime operations,
with distinct removal results. Calls are serialized by a nonblocking gate;
preserve facade and canonical host definition lifetimes.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### NativeReplacement.hpp

Include `ue/extension/NativeReplacement.hpp`; namespace `ue::extension`.

- `enum class EReplacementGeneration { None, Original, Candidate };`
- `enum class EReplacementPhase { Admission, Planning, Preparation, Loading, Activation, Publication, Compatibility, Withdrawal };`

**struct SReplacementFailure**

- `EReplacementPhase Phase;`
- `std::error_code Error;`
- `std::optional<SDependencyFailure> Dependency{};`
- `std::optional<SNativeLoadFailure> Load{};`
- `std::optional<SActivationFailure> Activation{};`
- `std::optional<SPublicationFailure> Publication{};`
- `std::optional<SRemovalFailure> Removal{};`

**struct SReplacementPreparationPolicy**

- `STrustPolicy Trust;`
- `SNativeEnvironmentPolicy Environment;`
- `SActivationPolicy Activation;`
- `SActivationPolicy Publication;`

**struct SReplacementAdmission**

- `STrustPolicy Trust;`
- `SActivationPolicy Authorize;`

**struct SReplacementLease**

- `EReplacementGeneration Generation;`
- `ContributionLease Lease;`

**class NativeReplacement final**

- `NativeReplacement() = default;`
- `NativeReplacement(const NativeReplacement&) = delete;`
- `NativeReplacement& operator=(const NativeReplacement&) = delete;`
- `NativeReplacement(NativeReplacement&&) = delete;`
- `NativeReplacement& operator=(NativeReplacement&&) = delete;`
- `[[nodiscard]] EReplacementGeneration Current() const noexcept;`
- `[[nodiscard]] std::expected<void, SReplacementFailure> Prepare(EReplacementGeneration generation, const ExtensionMetadata& metadata, const std::filesystem::path& path, const SHostEvidence& evidence, std::span<const contract::ContractView> contracts, SReplacementPreparationPolicy policy);`
- `[[nodiscard]] std::expected<void, SReplacementFailure> Switch(const SHostEvidence& originalEvidence, SReplacementAdmission originalAdmission, const SHostEvidence& candidateEvidence, SReplacementAdmission candidateAdmission);`
- `[[nodiscard]] TResult<SReplacementLease> Acquire(const information::ContributionId& id, SVersion version, const contributions::SResolutionRequirements& requirements);`
- `[[nodiscard]] NativeInvocationResult Invoke(const contributions::ContributionBinding& binding, contract::ArgumentSequenceView inputs, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy admission, invocation::SInvocationPolicy policy = {});`
- `[[nodiscard]] NativeInvocationResult InvokeProtected(const contributions::ContributionBinding& binding, contract::ArgumentSequenceView inputs, const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy admission, authority::EffectBindings effects, authority::AuthorityScopeView scope, invocation::SProtectedInvocationPolicy policy = {});`
- `[[nodiscard]] std::expected<void, SRemovalFailure> WithdrawCurrent(const SHostEvidence& evidence, STrustPolicy trust, SActivationPolicy policy);`
- `[[nodiscard]] std::expected<SRemovalReceipt, SRemovalFailure> FinishInactive(EReplacementGeneration generation, const SHostEvidence& evidence, STrustPolicy trust, SRemovalPolicy policy);`
