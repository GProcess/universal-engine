# Authority Enforcement

## 1. Scope

Task 038 establishes mediated protected effects within the trusted synchronous
native boundary. The direct native file-read and conservative effect-free
invocation paths remain available. Task 038 added no dependency or
universal permission taxonomy.
This document records the Task 038 foundation and its qualification.
Task 039 extends the authority model; see
[Delegation, Restriction and Revocation](delegation-restriction-revocation.md).

## 2. Responsibilities and public API

Host admission, contract declarations, property evidence and held authority
are independent. Registration, resolution, binding and an Enforced assessment
alone never grant authority.

| Header | Responsibility |
| --- | --- |
| ue/authority/ProtectedOperation.hpp | Owned acquired target and fixed checked native operation |
| ue/authority/AuthorityGrant.hpp | Move-only held authority, borrowed scope and exact checking |
| ue/authority/EffectBindings.hpp | Complete borrowed effect mapping, preflight and current-effect checks |
| ue/invocation/ProtectedInvocation.hpp | Protected endpoint, admission policy, scoped effect access and invocation |
| ue/invocation/Invocation.hpp | Shared checked invocation and phase-aware outcomes |

```mermaid
flowchart TD
    H[Trusted host] --> O[Acquire target and create operation]
    H --> G[Issue exact grant]
    O --> G
    O --> M[Complete effect mapping]
    D[Contract declarations] --> M
    C[Selected contribution] --> E[Protected endpoint]
    M --> E
    G --> S[Explicit borrowed scope]
    S --> I[InvokeProtected]
    E --> I
    I --> P[Effect-time enforcement]
    P --> O
```

ProtectedOperation::Create binds exact declarations and effect to an owned
native Value and a fixed typed target-check and operation pair. Creation
checks the target. No public raw target accessor, arbitrary path reopening
or requester-selected callback is available through the mediated path.
AuthorityGrant::Issue is reserved for the trusted host and associates
the exact operation and requirement. Equal textual identities do not grant
authority. Grants are move-only; moved-from grants are invalid.

### ProtectedOperation declaration reference

Include `ue/authority/ProtectedOperation.hpp`. The class owns its target
Value and borrows exact contract declarations and effect property. It is
move constructible noexcept, not default constructible, copyable or
assignable. Moving it invalidates its former association identity.

| Public operation | Result and boundary |
| --- | --- |
| Create | Static template over native target, request and response types and two non-null function pointers: observational check taking const target reference, and execution taking mutable target, const request and mutable response. Takes exact const declaration/effect reference wrappers and a Value by value; returns TResult<ProtectedOperation>. |
| Declarations, Effect | noexcept pointers to borrowed definitions, null if the owned target has no value. |
| CheckAssociations | noexcept TResult<void>; validates the live target and exact declared effect, without a callback. |
| CheckRequirement | noexcept TResult<void>; requires an exact valid AuthorityRequirement in the same declarations. |
| CheckRequest | noexcept TResult<void>; requires live input and response views with the exact native request/response types. |
| CheckTarget | TResult<void>; checks associations then calls the trusted observational callback. A failed result containing a zero error becomes InvalidState. |

Creation rejects incompatible target type or effect with invalid_argument
and propagates target-check failure. Structural association failure is
InvalidState; invalid requirements or request/response types are
invalid_argument. Public checks do not execute the protected effect or
grant authority. Creation and target observation may throw; the host
must obey the callback's observational contract. Execution is private
to the mediated invocation interface.

### EffectBindings declaration reference

Include `ue/authority/EffectBindings.hpp`. AuthorityRequirementView is
a span of const reference_wrapper<const ContractProperty> elements;
SEffectBinding contains a reference_wrapper<ProtectedOperation>
Operation and that Requirements view. EffectBindingSequenceView is a
span of const SEffectBinding. EffectBindings is copy/move constructible
noexcept, not default constructible or assignable.

| Public operation | Result and boundary |
| --- | --- |
| Create | Static noexcept TResult<EffectBindings> from ContributionView and EffectBindingSequenceView; validates complete exact mappings before returning. |
| Contribution, Bindings | noexcept values containing the borrowed contribution and mapping views. |
| CheckAssociations | noexcept TResult<void>; verifies current contribution/contract structure, complete effects and authority coverage, exact requirements and uniqueness. No callback. |
| CheckBinding | noexcept TResult<void>; verifies the selected binding and exact descriptor/signature/conditions/declarations association. |
| CheckAuthority | TResult<void>; complete current coverage before any target observation and after each successful observation. |
| CheckEffectAuthority | TResult<void>; finds the exact mapped operation, verifies its requirements, observes the target, then rechecks those grants. |

Incomplete or unsupported mapping is operation_not_supported; duplicate
effect mapping is Ambiguous, duplicate requirement within one mapping
is invalid_argument, and invalid property state is InvalidState.
Underlying structural and target-check errors propagate; missing current
coverage is permission_denied. The last two checks can call trusted
observations and are not noexcept. All public operations above are
nodiscard. The mapping holds no grants, owns no target or array and
never authorizes arbitrary effects.

## 3. Mapping and lifetime

EffectBindings::Create borrows the exact contribution, operation references
and requirement arrays. Every declared effect has one supported mapping
and at least one declared requirement; every authority requirement is
accounted for. All requirements, including descriptive ones, are conjunctive.
A shared requirement needs a separate applicable grant per operation.
Incomplete, ambiguous and unsupported mappings fail closed.

```mermaid
flowchart LR
    O[ProtectedOperation] --> V[Owned target Value]
    G[AuthorityGrant] --> O
    G --> R[Exact requirement]
    S[AuthorityScopeView] -. borrows .-> G
    M[EffectBindings] -. borrows .-> O
    M -. borrows .-> R
    E[ProtectedInvocationEndpoint] --> M
    P[ProtectedEffectAccess] -. per call .-> S
    P -. per call .-> M
```

All borrowed definitions, mapping arrays, operations, grants, endpoints
and callback state must remain alive and stable for their applicable
lifetimes. Do not move an associated operation while borrowers depend on it.
Do not replace a bound target or let per-call access escape. External
synchronization is required. There is no ambient authority, implicit
registry, caching or concurrent revocation guarantee.

## 4. Invocation and failures

InvokeProtected checks exact binding and pure input structure, requires
explicit trusted host admission, and preflights every mapped effect,
even if a particular execution might not take it. Mandatory evidence,
content validation and preconditions follow. The shared invocation
machinery calls business once, validates writer status and postconditions,
and publishes owned outputs only on success.

```mermaid
flowchart TD
    B[Exact binding and input structure] --> H[Host admission]
    H --> P[Complete authority preflight]
    P --> M[Mandatory property evidence]
    M --> V[ValidateBefore]
    V --> X[Business with ProtectedEffectAccess]
    X --> F[Writer and enforcement status]
    F --> A[ValidateAfter]
    A --> R[Publish owned result]
    B -->|Refused| N[Admission failure]
    H -->|Refused| N
    P -->|Refused| N
    X -->|Refused| Z[Execution failure]
    F -->|Invalid output| Y[Output failure]
```

Perform selects only the exact mapped operation, checks typed request
and response views and checks current grants and target validity before
calling the fixed native implementation. The first enforcement refusal
is retained, subsequent effects are refused, and an ignored refusal
cannot publish success. An authority-check exception marks access failed
before propagation. Authorized operational errors are distinct and may
be handled by trusted business code.

| Condition | Outcome |
| --- | --- |
| Missing admission or insufficient live authority | permission_denied |
| Unsupported or unmapped operation | operation_not_supported |
| Malformed request or association | invalid_argument or applicable structural error |
| Invalid live association or zero-valued failure | InvalidState where applicable |
| Authority gate failure before business | Admission |
| Enforcement refusal during business | Execution |
| Nonzero business error | Existing business-error precedence |

Native exceptions retain existing propagation and RAII semantics.
Output or postcondition failures cannot roll back effects already
performed. A failed invocation does not imply absence of effects.

## 5. Real resources and composition

The SDK and ProtectedResourceTests acquire separate FileReadAccess
resources before creating protected associations. Grants for A cannot
authorize B even with the same contract. A denied read does not consume
bytes or modify its destination through that denied operation. Direct
native GrantFileRead remains available to trusted issuers.

```mermaid
sequenceDiagram
    participant H as Trusted host
    participant A as Invocation A
    participant B as Invocation B
    participant F as File B
    H->>A: Explicit scope A
    A->>B: Empty nested scope
    B-->>A: Permission denied
    H->>A: Scope A and explicit scope B in state
    A->>B: Explicit borrowed scope B
    B->>F: Checked read
    F-->>B: Bytes
    B-->>A: Checked result
```

Each nested invocation needs a separately supplied applicable scope.
Borrowing authority for synchronous consumption is not delegation.
The multi-effect audit uses two effects and four grants with 1024
references. A missing grant prevents all effects. Invalidating the
second target after the first effect succeeds refuses further effects
without undoing the first. A new call checks validity independently.

With existing checked definitions, binding, endpoint, input arguments
and an applicable admission policy, a trusted caller uses:

```cpp
const std::array scope{std::cref(grant)};
const auto result = ue::invocation::InvokeProtected(
    binding, endpoint, inputs, scope, policy);
```

A trusted business callback receives ProtectedEffectAccess& and uses:

```cpp
return access.Perform(operation,
                      ue::information::ValueView::Borrow(request),
                      ue::information::MutableValueView::Borrow(response));
```

See examples/sdk-consumer/Main.cpp for the full file scenario.

## 6. Resource characteristics

Observed Task 038 x64 layouts across MSVC, GCC and Clang (alignment 8).
These are historical baselines; see
[Delegation, Restriction and Revocation](delegation-restriction-revocation.md)
for Task 039 layouts and measurements:

| Type | Size (bytes) |
| --- | ---: |
| ProtectedOperation | 64 |
| AuthorityGrant | 16 |
| AuthorityScopeView | 16 |
| SEffectBinding | 24 |
| EffectBindings | 56 |
| ProtectedInvocationEndpoint | 80 |
| ProtectedEffectAccess | 40 |
| SProtectedInvocationPolicy | 24 |

Object sizes exclude indirect storage, native resources, allocator
overhead and stack consumption. They are not ABI guarantees. Grant
lookup is linear in scope references for one requirement.

## 7. Performance qualification

Separate Release timing and allocation executables use a scalar
workload, separate operations translation unit and disabled IPO.
Seven samples per scenario; 1048576 light or 131072 heavy iterations
per sample and 1000 per allocation series. The long scope contains
255 repeated wrong-grant references followed by one applicable grant.

Median nanoseconds per operation:

| Workload | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Native owned target setup | 53.451 | 1.712 | 3.025 |
| Protected association setup | 87.054 | 13.495 | 14.869 |
| Issue held grant | 22.935 | 6.191 | 7.518 |
| Check exact held grant | 22.592 | 6.332 | 10.040 |
| Effect preflight scope 1 | 64.720 | 34.684 | 40.539 |
| Effect preflight scope 256 | 165.810 | 107.369 | 104.269 |
| Direct native scalar | 4.034 | 2.240 | 2.264 |
| Direct invalid target refusal | 7.371 | 4.559 | 4.454 |
| Protected invocation scope 1 | 371.521 | 183.824 | 149.480 |
| Protected invocation scope 256 | 570.732 | 326.066 | 302.011 |
| Protected invocation missing grant | 162.393 | 92.099 | 65.427 |
| Protected invocation wrong grant | 165.910 | 92.568 | 66.104 |

Six successful runs, 252 timing samples, 36 allocation series and
three positive controls. No tracked allocations in 30000 repeated-use
iterations. Protected setup requests one allocation of 8 bytes and
one free per operation on each toolchain. Native setup does the same
on MSVC; GCC and Clang report zero, consistent with possible allocation
elision rather than an API guarantee. Measured batches total 4000
allocations, 32000 requested bytes and 4000 frees, excluding controls.
No corrective optimization is justified by these measurements alone.
No I/O, concurrent throughput, universal latency or total process
memory guarantee is inferred.

## 8. Functional and instrumented qualification

| Stage | Ordinary CTest executions |
| --- | ---: |
| A | 198/198 |
| B | 204/204 |
| C | 210/210 |
| D | 216/216 |
| E2 targeted audit | 6/6 |
| Total before integrated qualification | 834/834 |

Includes 24 installed SDK executions, four new suites, 35 behavioral
groups and 19 static assertions. Instrumented builds use RelWithDebInfo,
warnings as errors, no app or benchmarks, and disabled IPO.

| Compiler | Instrumentation | Passed | CTest time (s) |
| --- | --- | ---: | ---: |
| MSVC 19.51.36260 | ASan | 35/35 | 2.41 |
| GCC 16.2.1 | ASan, UBSan, leak detection | 35/35 | 0.46 |
| Clang 22.1.8 | ASan, UBSan, leak detection | 35/35 | 0.37 |
| Total | | 105/105 | 3.24 |

No sanitizer diagnostic was reported in these local executions.
Absence of diagnostics is not proof of universal memory safety.

## 9. Integrated qualification

All twelve ordinary build configurations complete successfully with
project warnings treated as errors. Eight configurations execute tests;
four configurations without tests report empty inventories.

| Configuration | Passed | CTest time (s) |
| --- | ---: | ---: |
| MSVC Debug | 56/56 | 8.10 |
| MSVC Release | 56/56 | 9.26 |
| GCC Debug | 58/58 | 4.99 |
| GCC Release | 58/58 | 6.81 |
| Clang Debug | 58/58 | 5.50 |
| Clang Release | 58/58 | 5.49 |
| MSVC without application | 40/40 | 8.73 |
| GCC without application | 40/40 | 6.68 |
| Total | 424/424 | 55.56 |

Task 038 completes 1258 ordinary CTest executions, including
32 installed SDK executions, and 105 instrumented executions.
The 1363 successful CTest executions are repeated qualifications,
not unique tests. Six separate benchmark runs also pass.
All nineteen benchmark executable targets build with each of the
three toolchains, for 57 build qualifications. Timing and allocation
measurements are not repeated.

### Distribution qualification

Five packaging operations produce eleven verified profile archives.
Runtime, SDK and Complete contain 5, 48 and 76 regular files.

| Compiler | Runtime (bytes) | SDK (bytes) | Complete (bytes) |
| --- | ---: | ---: | ---: |
| MSVC | 32776 | 137323 | 352019 |
| GCC | 22770 | 52269 | 224105 |
| Clang | 21170 | 51035 | 221925 |

Library-only SDK archives measure 137344 bytes with MSVC and
52265 bytes with GCC. The eleven archives total 1305001 bytes.
The packaging process reports eleven SHA-256 checksums,
24 successful standalone scenarios, eight successful archive SDK
consumptions and eight SDK version validations.

These local measurements describe the qualification snapshot before
final documentation completion. They do not establish independent
archive inspection, authenticity, deterministic archive sizes or
reproducible binary output. The Task 038 development archives carried
version 0.1.0.

### Documentation qualification

All twelve Round 35 decision identifiers and 100 Mermaid diagram
blocks are present, including four introduced by Task 038.
Source formatting and Git whitespace checks pass. Counting diagram
blocks does not establish graphical rendering. The exact changed-file
inventory contains 23 paths.

## 10. Technical decisions

| ID | Decision |
| --- | --- |
| AE-35-01 | Establish effective enforcement for engine-managed protected effects within the trusted synchronous native boundary. Preserve direct native FileReadAccess/GrantFileRead and the existing conservative effect-free Invoke path. Host admission, trust, property evidence and authorization are distinct. No untrusted execution or sandbox claim. |
| AE-35-02 | Use existing typed ContractPropertyId and exact live declaration associations for effect/authority requirement references. No new universal permission taxonomy or identity/authentication system. Textual identity, declared effects, registration, binding or an Enforced assessment alone never grant authority. |
| AE-35-03 | Introduce a host-established checked protected-operation association that binds a supported operation to an actual acquired resource or stable target and a fixed trusted implementation. Host-controlled construction and private resource access; no requester-selected callback, arbitrary path reopening or public raw target accessor in the mediated path. Exact association identity is required; external synchronization and stable resource identity/lifetime obligations are explicit. |
| AE-35-04 | Separate issuance and consumption. An explicit trusted-host grant identifies the exact protected-operation association and an applicable authority requirement, not just a permission name or address. Grants are noncopyable, move-only held authority with invalid absent/moved-from state; no default grant, arbitrary self-issuance by a requester, implicit authority increase or unrestricted transferable token. Host issuance remains a trusted contract, not authentication. No replacement of bound target behind a live grant; resource association remains stable. Task039 adds controlled delegation/restriction/revocation. |
| AE-35-05 | Use an explicit caller-supplied borrowed authority scope for each protected invocation, containing only applicable held grants; no ambient authority, global registry, automatic lookup of host grants or mandatory heap allocation for a scope. Scope/definitions/grants remain alive and stable for the synchronous call. Passing a scoped borrow for consumption is not a delegation grant; no persistence or automatic propagation into nested calls. |
| AE-35-06 | Associate protected executable behavior with explicit finite effect bindings for the actual selected contribution and contract. Each declared effect must map to a supported protected-operation association and at least one declared authority requirement; every authority requirement must be accounted for. Multiple requirements are conjunctive; exact grant coverage required for every mapped operation/requirement, including descriptive declarations. Missing, partial, ambiguous, unknown or unmapped declarations are refused; no implicit permission hierarchy or matching by text alone. Initial mapping is fixed for the call; no arbitrary input-dependent target selection, wildcard, or hidden effect adaptation. |
| AE-35-07 | Keep the existing effect-free entry point conservative; introduce an explicit protected invocation path with a narrowly scoped effect-access interface passed to its trusted callable, not a global context. Reuse shared validation/output/result machinery and exact structural binding, and avoid duplicated execution pipeline where practical. The original effect-free endpoint cannot acquire authority by setting an admission flag. |
| AE-35-08 | Preserve ordered checks: live exact associations, complete supported effect/authority mapping and pure input structure; explicit host admission; preflight sufficient live grants for every declared effect; applicable mandatory property evidence; ValidateBefore; one business call; writer/status validation; ValidateAfter; publish. No content/condition/assessment/business callback before admission and authority preflight; host admission itself is trusted and must not perform protected business effects. Pure structure checks do not execute effects. Mandatory evidence remains independent and cannot bypass actual enforcement. Conditional effects are conservatively preflighted even if not taken. |
| AE-35-09 | Effect access is mediated at actual use: the per-call interface accepts only a declared, bound operation and its checked arguments; checks exact operation/target/requirement associations, live sufficient grants and request validity before invoking the fixed protected implementation. Reuse typed native access, with no arbitrary untyped pointer conversion or implicit adaptation; no raw resource handed to the business callable. No stale admission reused as authorization. Subsequent effect attempts after authority refusal are rejected; first enforcement refusal retained so ignored refusal cannot publish successful outputs. Authorized operational errors remain distinct and may be handled by the callable. |
| AE-35-10 | Keep TResult/error_code and phase-aware InvocationResult; missing/insufficient authority is permission_denied, unsupported/unmapped mechanisms operation_not_supported, malformed structure invalid_argument or applicable existing structural error. Before business entry report Admission for authority gate failure; during business report Execution for an enforcement refusal, retaining first refusal if the business returns success. Preserve prior nonzero business-error precedence and RAII/exception behavior; no partial successful result or external rollback promise. No claim that a failed call caused no effects. |
| AE-35-11 | First protected demonstration uses an actual host-acquired FileReadAccess bound to a stable association, read only from that resource through the mediated path, no new path supplied during invocation. Demonstrate two distinct acquired files/targets, scope mismatch denial without consuming bytes or modifying destination through the denied operation, missing/wrong grant, valid read and invalid held access; retain direct native path. Trusted callbacks outside the mediated operation (admission, assessors, validators, conditions and behavior state) must not bypass protections; arbitrary in-process code remains outside isolation guarantees. No issuer-controlled revocation, expiry, concurrent revocation, generalized filesystem confinement or auth of external principals in Task038. |
| AE-35-12 | Qualify exact mapping/associations, issuance and absent/moved-from scope, all-of requirements, preflight/order, effect-time enforcement and ignored denial, wrong target and repeated/composed calls without implicit authority, error/exception and cleanup paths, native compatibility, installed SDK, allocation/performance baselines, sanitizers, docs/distributions. Maintain low overhead and no new dependency, no premature version bump. Task039 supplies delegation/restriction/revocation guarantees; Task040 consolidates M03 including reproducibility qualification. |

## 11. Qualification boundary

Trusted native callbacks, including admission, assessors, validators,
conditions and behavior state, must not bypass mediation. Arbitrary
in-process native code is not isolated. Task 038 did not establish
issuer-controlled revocation or expiry. Task 039 extends these gates
with controlled issuance, delegation, restriction and revocation; see
[Delegation, Restriction and Revocation](delegation-restriction-revocation.md).
No external authentication, concurrent revocation, general filesystem
confinement, distributed authority, automatic delegation or rollback
is established by Task 038. For integrated evidence see the
[Task 040 qualification](dynamic-foundation-qualification.md).

## 12. References

- [Operational Architecture](operational-architecture.md)
- [Foundation Decisions](foundation-decisions.md)
- [Initial Authority and Protected Access](initial-authority.md)
- [Dynamic Contracts](dynamic-contracts.md)
- [Resolution and Binding](resolution-binding.md)
- [Dynamic Invocation](dynamic-invocation.md)
- [SDK Integration](sdk-integration.md)
- [Implementation Roadmap](roadmap.md)
