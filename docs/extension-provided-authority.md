# Extension-provided authority

Task 079 introduces an optional trusted-native restrictive policy point.
An extension selects existing grants, not new authority. The resource
owner and existing protected invocation remain the authority boundary.

```mermaid
flowchart TD
    A["Exact policy point / protected target"] --> B["Independent host admission"]
    C["Caller-held stable grants"] --> D["Host-only mapping and descriptive snapshot"]
    B --> D
    D --> E["Typed policy invocation / selection indices"]
    E --> F["Renew admission / validate exact live subset"]
    F --> G["Existing InvokeProtected"]
    G --> H["Existing preflight and effect-time authority"]
    H --> I["Mediated resource operation"]
```

The versioned ue.authority.restrict contract has one required request
input (SAuthorityPolicyRequest, semantic ue.authority.policy_request,
native representation ue.authority.policy_request.native) and one
required selection output (AuthoritySelection, semantic
ue.authority.selection, representation ue.authority.selection.native).
All use version 1.0.0. The request borrows descriptive target/contract
identities, an explicitly supplied context label, exact mapping
description and indexed grant applicability observations. No grant,
revoker, protected operation handle, raw target or issuance callback
is exposed. These descriptions and applicability observations are
not proof of authorization. The native policy is trusted, not sandboxed.

The caller supplies stable owners, scope, mappings, input and applicable
leases. The point gate covers the complete synchronous operation and
result construction. Host admission is independent of origin and held
authority. The initial profile accepts only trusted native policy and
protected target; unsupported isolation refuses without fallback.
The policy contract must have complete empty effect and authority
declarations. Existing invocation admission and mandatory property
assessment remain independent.

At most 64 original grant references and 64 mapped requirements,
configurable downward; selection at most 64 and no more than original
scope; context at most 128 bytes and explicit argument count limit.
Repeated original references and invalid empty grants refuse. Policy
indices are bounded, unique and in range. Unrelated, expired or revoked
selected grants refuse. The host retains original scope order regardless
of policy ordering. An empty selection stays empty. No fallback to the
original scope, delegation, issuance or persistent authorization ticket.

The host snapshots exact scope and mapping identities before admission
callbacks, checks that the original references were not substituted,
renews live point/provider/target admission, then independently validates selected
grant eligibility and passes only the subset to InvokeProtected.
The existing protected path verifies full current coverage, target
observations, mandatory properties and each effect-time authorization.
Revocation and ancestor restrictions remain effective; no cached allow.
The host must maintain admission and leases through the operation;
the existing grant API requires external synchronization and does not
claim concurrent revocation guarantees. No automatic propagation,
retry or rollback. Result ownership and borrowed definitions retain
their ordinary lifetime rules.

Failure retains selection/admission/policy/subset/renewal/protected
invocation phase, original nested invocation failure or exception,
selected count and conservative possible behavior facts. A behavior
fact does not prove a protected effect occurred; trusted target
operations can fail after partial work. Existing effect enforcement
cannot be bypassed by ignoring a refusal.

The independent SDK example restricts a resource-update operation to
an interactive context and allowlisted requirement. An ordinary
protected invocation with the same held grants would otherwise
succeed in the denied context. Tests exercise actual resource updates,
foreign/duplicate/out-of-range/oversized selections, expired grants,
ancestor revocation before and during protected invocation, ignored
failure, wrong operation, mandatory evidence, stale point and reentry.
Paired benchmarks compare a fixed checked policy and the selected
point path; both perform the same policy invocation and actual effect.
The fixed path has pre-established mappings and omits the generic
catalog and snapshot validation overhead. Separate timing and
allocation programs; registration/setup excluded.

See [Custom Extension Points](custom-extension-points.md),
[Initial Authority](initial-authority.md),
[Authority Enforcement](authority-enforcement.md) and
[Delegation, Restriction and Revocation](delegation-restriction-revocation.md).

## Installed public declaration reference

This profile selects a subset of the host's existing scope by index, not by
exposing raw grants or operation handles to the policy provider. Host
authorization and live leases apply independently to the policy and target;
selected indices are checked and authority is renewed before protected
invocation. The unsupported/default profile refuses, and requiring unavailable
isolation is not a fallback. Failure retains stage and conservative
policy/target execution facts, not proof of effects or rollback.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### ExtensionAuthority.hpp

Include `ue/extension/ExtensionAuthority.hpp`; namespace `ue::extension`.

- `inline constexpr std::string_view AuthorityPolicyIdentity = "ue.authority.restrict";`
- `inline constexpr SVersion AuthorityPolicyVersion{1, 0, 0};`
- `inline constexpr std::size_t MaxPolicyScope = 64;`
- `inline constexpr std::size_t MaxPolicyRequirements = 64;`
- `inline constexpr std::size_t MaxPolicyContext = 128;`

**struct SPolicyRequirement**

- `std::string_view Effect;`
- `std::string_view Requirement;`

**struct SPolicyGrant**

- `std::size_t Index;`
- `std::optional<std::size_t> Requirement;`
- `bool Applicable;`

**struct SAuthorityPolicyRequest**

- `std::string_view Target;`
- `SVersion TargetVersion;`
- `std::string_view Contract;`
- `SVersion ContractVersion;`
- `std::string_view Context;`
- `std::span<const SPolicyRequirement> Requirements;`
- `std::span<const SPolicyGrant> Grants;`

**Namespace declarations (continued)**

- `using AuthoritySelection = std::vector<std::size_t>;`
- `enum class EAuthorityPolicyStage { Select, Invoke };`
- `enum class EAuthorityPolicyProfile { Unsupported, TrustedNative };`
- `enum class EAuthorityPolicyPhase { Selection, Admission, Policy, Subset, Renewal, ProtectedInvocation };`

**struct SAuthorityPolicyFacts**

- `bool PolicyMayHaveRun = false;`
- `bool TargetMayHaveRun = false;`
- `std::size_t Selected = 0;`

**struct SAuthorityPolicyFailure**

- `EAuthorityPolicyPhase Phase;`
- `std::error_code Error;`
- `SAuthorityPolicyFacts Facts;`
- `std::optional<invocation::SInvocationFailure> Invocation;`
- `std::exception_ptr Exception;`

**struct SAuthorityPolicySuccess**

- `invocation::InvocationOutputs Outputs;`
- `SAuthorityPolicyFacts Facts;`

**Namespace declarations (continued)**

- `using AuthorityPolicyResult = std::expected<SAuthorityPolicySuccess, SAuthorityPolicyFailure>;`
- `using AuthorityPolicyAuthorization = bool (*)(EAuthorityPolicyStage, const contributions::ContributionBinding&, const invocation::InvocationEndpoint&, const contributions::ContributionBinding&, const invocation::ProtectedInvocationEndpoint&, void*) noexcept;`

**struct SAuthorityPolicyPolicies**

- `PointAdmissionOperation Point = nullptr;`
- `invocation::SInvocationPolicy Policy;`
- `invocation::SProtectedInvocationPolicy Target;`
- `AuthorityPolicyAuthorization Authorize = nullptr;`
- `void* Context = nullptr;`
- `EAuthorityPolicyProfile Profile = EAuthorityPolicyProfile::Unsupported;`

**struct SAuthorityPolicyLimits**

- `std::size_t Scope;`
- `std::size_t Requirements;`
- `std::size_t Arguments;`
- `std::size_t Selection;`
- `bool RequireIsolation = false;`

**class ExtensionAuthority final**

- `[[nodiscard]] static AuthorityPolicyResult Invoke(PointCatalog& catalog, const PointHandle& point, const PointBinding& selected, const invocation::InvocationEndpoint& provider, const contributions::ContributionBinding& target, const invocation::ProtectedInvocationEndpoint& endpoint, contract::ArgumentSequenceView inputs, authority::AuthorityScopeView scope, std::string_view context, SAuthorityPolicyLimits limits, SAuthorityPolicyPolicies policies);`
