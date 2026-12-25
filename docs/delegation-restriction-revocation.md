# Delegation, Restriction and Revocation

## 1. Scope

Task 039 extends the exact native protected-operation/requirement grant
introduced in Task 038. Controlled issuance, delegation, restriction,
expiry and issuer-controlled revocation operate within the trusted
synchronous native boundary. Direct issuance, direct native access and
effect-free invocation remain available. For the distinction between
direct file access and mediated grants, see [initial authority](initial-authority.md)
and [authority enforcement](authority-enforcement.md).

No global registry, permission hierarchy, persistent token, external
authentication, hostile-code isolation or new dependency is introduced.

## 2. Public API and ownership

All additional public types are in ue/authority/AuthorityGrant.hpp.

| API | Responsibility |
| --- | --- |
| AuthorityGrant::Issue | Trusted direct issuance without delegation, expiry or revoker |
| SControlledAuthority::Issue | Trusted controlled root issuance |
| SControlledAuthority::Delegate | Explicit restricted child issuance from a held controlled grant |
| SAuthorityRestrictions | Remaining delegation depth and optional monotonic expiry |
| AuthorityRevoker::Revoke | Explicit irreversible, idempotent node revocation |
| AuthorityGrant::HasValue | Presence only |
| AuthorityGrant::Matches | Exact structural association only |
| AuthorityGrant::Restrictions | Optional descriptive restrictions |
| AuthorityGrant::IsApplicable | Current eligibility without target observation |
| AuthorityScopeView | Explicit borrowed scope, no authority propagation |

SControlledAuthority returns a move-only Grant and a separate move-only
Revoker. Possessing or borrowing a grant does not confer revocation rights.
The host issuance interface is a trusted contract, not authentication.
A direct or absent grant cannot derive a controlled child.

```mermaid
flowchart TD
    H[Trusted host] --> D[Direct grant]
    H --> I[Controlled issuance]
    I --> G[Held grant]
    I --> R[Separate revoker]
    G --> N[Private shared state]
    R --> N
    N -. borrows .-> O[Exact protected operation]
    N -. borrows .-> Q[Exact requirement]
    D -. borrows .-> O
    D -. borrows .-> Q
```

Each controlled node stores immutable exact operation and requirement
references, immutable restrictions, an immutable strong parent link
when derived, and a monotonic revoked flag. Nodes do not own the target,
declarations or requirement. The operation retains exclusive target ownership.

Moving a grant transfers the capability and invalidates the source.
Moving a revoker transfers control. Neither operation revokes a node.
Destroying either capability does not revoke authority. Descendants
retain ancestor state independently of ancestor grant objects. Destroying
the last revoker relinquishes that node's explicit control capability,
but ancestor revocation and expiry remain effective.

Operations, definitions, grants referenced by scopes, mapping arrays
and callback state must remain alive and stable for their applicable
lifetimes. Moving an operation invalidates its former association; grants
do not follow. No address reuse or replacement of a live bound target.
External synchronization is mandatory.

### Installed declaration details

Include `ue/authority/AuthorityGrant.hpp`. The two capability owners
are default constructible (absent), move constructible noexcept, and
neither copyable nor assignable.

| Declaration | Parameters, result and boundary |
| --- | --- |
| MaxAuthorityDelegationDepth | Inline constexpr size_t, 64. |
| SAuthorityRestrictions | DelegationDepth (size_t, default zero), ExpiresAt (optional steady_clock time_point, default absent). |
| AuthorityGrant::Issue | Reference wrappers to const ProtectedOperation and ContractProperty; TResult<AuthorityGrant>. Checks exact requirement and observes the target. |
| AuthorityGrant::HasValue | noexcept bool; an operation association is present. |
| AuthorityGrant::Matches | Const operation and requirement references; noexcept bool comparing exact addresses. |
| AuthorityGrant::Restrictions | noexcept optional restriction value; absent for direct or absent grants. |
| AuthorityGrant::IsApplicable | Const operation and requirement references; noexcept bool checking matching identity and live ancestry eligibility. |
| AuthorityRevoker::HasValue | noexcept bool; control state is present. |
| AuthorityRevoker::Revoke | noexcept TResult<void>; absent state is InvalidState, otherwise marks the node revoked. |
| SControlledAuthority | Aggregate of Grant and Revoker; neither owns the associated target. |
| SControlledAuthority::Issue | Same exact reference wrappers plus optional restriction argument; TResult<SControlledAuthority>. Rejects root depth above 64 as invalid_argument. |
| SControlledAuthority::Delegate | Const parent grant reference and optional restrictions; TResult<SControlledAuthority>. Rejects absent/direct parents, inapplicability or attenuation violations as permission_denied; propagates structural requirement failure. |
| AuthorityScopeView | Span of const reference_wrapper<const AuthorityGrant> elements. |
| CheckAuthority | Const operation, const requirement and borrowed scope; TResult<void>. Checks requirement, current coverage, target observation, then coverage again. |

All result-bearing and observation functions are nodiscard. Controlled
issuance and derivation allocate shared state and are not noexcept;
allocation or trusted callback exceptions are not converted into a
blanket no-throw guarantee. CheckAuthority and direct issuance can
invoke a trusted target observation; pure applicability does not.
No public method grants ownership of the operation or requirement.
Keep all borrowed definitions, owners and scope elements alive and
externally synchronized for the applicable use.

## 3. Delegation and restriction

A currently applicable controlled parent may derive a child only for the
same exact operation and requirement. The parent is not consumed.
The child has independent control state and its own revoker.

Root and child budgets default to zero. A root may select a budget
up to MaxAuthorityDelegationDepth (64 edges). A child budget must not
exceed the parent budget minus one; exhausted parents cannot delegate.
A chain of 64 delegation edges contains 65 state nodes. The limit bounds
ancestry checks and ownership-chain destruction; it is not a universal
architectural permission hierarchy.

```mermaid
flowchart TD
    R[Root - budget 2] --> A[Child A - budget 1]
    R --> B[Child B - budget 0]
    A --> L[Leaf - budget 0]
    X[Revoke A] --> A
    A -. invalidates .-> L
    B --- S[Independent sibling remains applicable]
```

Restriction attenuates an indivisible exact grant through depth and expiry,
or selects an explicit borrowed subset of held grants for a scope.
A subset does not change source grants or create persistent authority.
No cross-resource substitution, combining grants to broaden authority,
arbitrary predicate language, quotas or input-specific filtering is provided.

## 4. Expiry and current applicability

Expiry uses std::chrono::steady_clock. No deadline means no time
restriction at that node. Omitted child deadlines inherit the parent's
deadline; an earlier or equal deadline is accepted, a later deadline
than a finite parent deadline is refused. At now >= deadline the grant
is no longer applicable.

Issuance or derivation may construct an already expired inactive state;
it conveys no usable authority and cannot be delegated. An applicable
parent is still required for derivation. Derivation checks the live
structural requirement and parent eligibility without observing the target.
Target validity is checked by the existing gates when authority is used.

IsApplicable first compares the exact association, then iteratively
checks the held node and every ancestor for revocation, association and
expiry. It samples the trusted monotonic clock once per check, lazily
when the first finite deadline is encountered. No caller-supplied time,
cached allow decision or wall-clock/persistent expiry is used.

```mermaid
flowchart TD
    A[Exact association] --> B{Matches?}
    B -->|No| F[Not applicable]
    B -->|Yes| C{Current node exists?}
    C -->|No| T[Applicable]
    C -->|Yes| D{Association valid and not revoked?}
    D -->|No| F
    D -->|Yes| E{Finite deadline elapsed?}
    E -->|Yes| F
    E -->|No| P[Advance to parent]
    P --> C
```

Explicit revocation is irreversible and idempotent. Revoking a node
invalidates that node and all descendants through live ancestry checks.
It does not revoke siblings or parents, close a resource, undo an effect,
erase disclosed information or interrupt an already entered native operation.

## 5. Enforcement and composition

Standalone CheckAuthority and EffectBindings check current applicability
rather than structural matching alone. A revoked, expired, absent or
unrelated candidate does not poison an otherwise sufficient scope.
All mapped requirements are conjunctive and must have coverage before
any target observation.

Standalone checking and effect-time checking repeat coverage after a
successful target observation. Preflight repeats complete coverage after
each successful observation before continuing. This handles reentrant
revocation and expiry without reusing stale authorization. Effect-time
checking is specific to the selected mapped effect; it is not a cached
preflight ticket. Host admission, mandatory property assessment and
other invocation contracts remain independent.

```mermaid
sequenceDiagram
    participant H as Host
    participant P as Protected invocation
    participant A as Authority gate
    participant T as Trusted target
    H->>P: Explicit scope and endpoint
    P->>A: Current complete coverage
    A->>T: Observe target
    T-->>A: Observation result
    A->>A: Recheck coverage
    A-->>P: Admission result
    P->>A: Perform exact effect
    A->>A: Current mapped coverage
    A->>T: Observe target
    A->>A: Recheck mapped coverage
    alt Applicable
        A->>T: Execute native operation
    else Missing, revoked or expired
        A-->>P: Sticky enforcement refusal
    end
```

Trusted observation failures retain existing precedence; exceptions
propagate with RAII and do not undo revocation. A successful observation
cannot conceal a reentrant revocation. Missing or insufficient held
authority and excessive delegation return permission_denied; an oversized
root budget returns invalid_argument. Existing structural errors are
preserved; an absent or moved-from revoker returns InvalidState.
Admission/Execution phases, first sticky enforcement refusal and existing
business-error precedence remain unchanged.

Nested invocations require explicit scopes. Tests read two independently
acquired files: expired and foreign descendants cannot consume bytes;
an intermediate revocation invalidates its leaf but not its sibling.
A nested read may complete before the outer authority is revoked,
preventing the outer effect while retaining the completed nested effect.
Independent direct grants can still authorize the original resources.
There is no ambient propagation, automatic rollback or target replacement.

## 6. Resource characteristics

Observed x64 layouts across MSVC, GCC and Clang, alignment 8 bytes:

| Type | Size (bytes) |
| --- | ---: |
| AuthorityGrant | 32 |
| AuthorityRevoker | 16 |
| SControlledAuthority | 48 |
| SAuthorityRestrictions | 24 |
| AuthorityScopeView | 16 |
| ProtectedOperation | 64 |
| SEffectBinding | 24 |
| EffectBindings | 56 |
| ProtectedInvocationEndpoint | 80 |
| ProtectedEffectAccess | 40 |
| SProtectedInvocationPolicy | 24 |

Task 038's AuthorityGrant was 16 bytes. A controlled root or child
requested one 80-byte allocation including shared ownership storage
on all three measured toolchains. A 65-node chain therefore represents
5,200 requested bytes if all nodes remain alive, excluding public
objects, allocator overhead and target storage. This is a derived
estimate, not a measured peak. Direct issuance and repeated checks,
revocation and invocation without owned outputs performed no tracked
ordinary allocations in the qualified cases.

Ancestry traversal is bounded and linear in depth. Coverage scans
scope references; a mismatched association can be rejected without
ancestry traversal. Complete preflight with E effects checks full
coverage E+1 times. No ABI or universal latency guarantee is made.

## 7. Performance qualification

Release, C++23, IPO disabled; existing authority benchmark and allocation
benchmark targets were extended from 12 to 37 cases. Each timing case
uses seven samples of 1,048,576 light or 131,072 heavy iterations;
allocation cases use 1,000 iterations. Separate operation translation
units and validated checksums preserve meaningful workloads.
Three toolchains completed six runs, 777 timing samples and 111
allocation series, with three positive instrumentation controls.

Medians in nanoseconds per operation:

| Case | MSVC | GCC | Clang |
| --- | ---: | ---: | ---: |
| Native owned target setup | 35.697 | 1.956 | 2.282 |
| Protected association setup | 46.371 | 13.795 | 15.084 |
| Direct issue | 18.236 | 6.125 | 7.453 |
| Direct check | 17.303 | 7.154 | 10.143 |
| Preflight scope 1 | 43.216 | 38.579 | 31.674 |
| Preflight scope 256 | 178.925 | 172.751 | 165.838 |
| Native scalar | 2.950 | 2.336 | 2.449 |
| Native invalid target | 5.254 | 4.324 | 4.102 |
| Direct protected invocation scope 1 | 227.507 | 175.992 | 158.142 |
| Direct protected invocation scope 256 | 519.096 | 472.051 | 482.024 |
| Missing grant invocation | 106.819 | 82.124 | 70.579 |
| Wrong grant invocation | 117.389 | 81.947 | 74.751 |
| Controlled root setup | 80.826 | 22.564 | 32.938 |
| Delegate depth 1 setup | 76.309 | 26.378 | 34.453 |
| Delegate depth 64 setup | 304.757 | 235.464 | 250.791 |
| Controlled setup and first revocation | 88.440 | 23.503 | 34.095 |
| Repeated root revocation and check | 4.776 | 2.972 | 3.293 |
| Direct applicability | 4.386 | 2.978 | 2.505 |
| Controlled applicability depth 0 | 4.874 | 3.688 | 3.280 |
| Delegated applicability depth 1 | 5.823 | 4.377 | 3.924 |
| Delegated applicability depth 16 | 27.708 | 21.431 | 24.181 |
| Delegated applicability depth 64 | 115.602 | 112.626 | 113.372 |
| Finite applicability depth 64 | 132.443 | 127.720 | 124.601 |
| Revoked ancestor refusal depth 64 | 115.770 | 111.169 | 113.378 |
| Expired root applicability refusal | 20.125 | 16.461 | 18.363 |
| Check authority depth 64 | 268.640 | 228.879 | 234.164 |
| Delegated preflight depth 64 scope 1 | 298.068 | 258.820 | 250.832 |
| Delegated preflight depth 64 scope 256 | 547.195 | 390.259 | 383.920 |
| Controlled invocation depth 0 | 342.676 | 179.604 | 160.222 |
| Delegated invocation depth 1 | 323.199 | 185.997 | 163.189 |
| Delegated invocation depth 16 | 598.009 | 262.157 | 246.972 |
| Delegated invocation depth 64 | 761.324 | 627.539 | 601.916 |
| Finite invocation depth 64 | 774.284 | 719.054 | 652.762 |
| Invocation revoked ancestor depth 64 | 213.065 | 193.380 | 181.296 |
| Invocation expired root | 120.805 | 96.879 | 101.121 |
| Delegated invocation depth 64 scope 256 | 1011.502 | 966.908 | 924.314 |
| Delegated invocation depth 64 revoked scope 16 | 7139.943 | 7278.507 | 7219.599 |

Setup cases include destruction and eligibility checks. Depth-64 setup
derives one child from a prepared depth-63 parent, not the entire chain.
Repeated revocation includes a denial check. Scope 256 repeats a wrong
association 255 times before one valid candidate. Revoked scope 16
repeats the same revoked depth-64 candidate 15 times before a valid
independent candidate; it is not a set of independently issued grants.
All fixture chains except measured setup nodes are prepared outside
measured loops.

| Toolchain | Allocations | Deallocations | Requested bytes |
| --- | ---: | ---: | ---: |
| MSVC | 6000 | 6000 | 336000 |
| GCC | 5000 | 5000 | 328000 |
| Clang | 5000 | 5000 | 328000 |
| Total | 16000 | 16000 | 992000 |

Of 111,000 instrumented iterations, 93,000 explicitly require zero
ordinary allocations and 95,000 recorded none. GCC and Clang also
recorded none in native owner setup, consistent with optimization.
The tracker covers ordinary new/delete, not all aligned allocations,
allocator metadata or external allocations. All measured allocations
were balanced.

The Task 038 comparison uses separate campaigns. Large direct scopes
under GCC and Clang show additional coverage cost, while small-scope
results vary. MSVC controlled invocation depth 0, 1 and 16 exhibit
substantial sample dispersion; apparent nonmonotonic timing is not
evidence of a speedup. Measurements are workload-specific, not
general I/O latency guarantees. No speculative optimization or
authorization cache was added.

## 8. Functional and instrumented qualification

| Configuration | A (s) | B (s) | C (s) | D2 targeted (s) |
| --- | ---: | ---: | ---: | ---: |
| MSVC Debug | 6.25 | 5.95 | 5.94 | 0.04 |
| MSVC Release | 7.65 | 7.31 | 7.57 | 0.05 |
| GCC Debug | 4.06 | 4.48 | 4.27 | 0.01 |
| GCC Release | 6.02 | 6.23 | 8.06 | 0.00 |
| Clang Debug | 3.85 | 3.95 | 4.59 | 0.00 |
| Clang Release | 4.77 | 4.69 | 5.32 | 0.00 |
| Total | 32.60 | 32.61 | 35.75 | 0.10 |

A, B and C each passed 216 ordinary CTest executions across six
configurations, including six installed SDK tests per increment.
D2 passed six targeted ordinary executions. Before integrated
qualification: 654 ordinary executions including 18 SDK installations,
consumption, version verification and relocation checks.

Nineteen added behavioral groups and six static assertions cover
controlled issuance, independent roots, transfer, depth, deadlines,
subtree revocation, ancestor state lifetime, reentrant revocation,
conjunctive and alternative scopes, real resources, nested invocation,
sticky refusal, observation errors and exceptions, and target cleanup.
Tests use deterministic extreme deadlines; no sleep-dependent boundary
or deterministic equality-at-now measurement is claimed.

| Instrumented configuration | Passed | CTest time (s) |
| --- | ---: | ---: |
| MSVC ASan | 35/35 | 1.51 |
| GCC ASan, UBSan, LSan | 35/35 | 0.50 |
| Clang ASan, UBSan, LSan | 35/35 | 0.50 |
| Total | 105/105 | 2.51 |

No sanitizer diagnostics were reported in these runs. Sanitizers
provide evidence for exercised paths, not a universal proof of safety.

## 9. Integrated qualification

The local integrated qualification completed twelve build configurations.
Eight configurations executed tests; four correctly registered no tests.

| Configuration | Passed | CTest time (s) |
| --- | ---: | ---: |
| MSVC Debug | 56/56 | 7.89 |
| MSVC Release | 56/56 | 9.58 |
| GCC Debug | 58/58 | 5.40 |
| GCC Release | 58/58 | 7.53 |
| Clang Debug | 58/58 | 5.29 |
| Clang Release | 58/58 | 5.35 |
| MSVC without application | 40/40 | 8.80 |
| GCC without application | 40/40 | 6.92 |
| Total | 424/424 | 56.76 |

The MSVC and GCC without-tests and library-only configurations
built successfully with empty test inventories. Application presence,
absence and version checks passed. Eight installed SDK CTest
executions passed during integrated qualification.

All nineteen existing benchmark targets built successfully on each
of the three toolchains (57 target validations). The benchmark
measurements from section 7 were not repeated.

Five local packaging operations produced eleven qualified archives.
Runtime and Complete passed 24 standalone scenarios, including six
verified binary transfers (45,064 bytes on MSVC, 30,919 bytes on GCC
and 21,183 bytes on Clang, each verified twice). All eight SDK-bearing
archives passed independent consumer builds, execution and version
validation through the packaging procedure.

The following sizes, file counts and SHA-256 values describe the
local Release distribution snapshot produced before finalizing this
section and the roadmap. The archive contents and digests are not
claims about the final committed or remotely produced distributions.

| Toolchain | Profile | Archive bytes | Regular files | SHA-256 |
| --- | --- | ---: | ---: | --- |
| MSVC | Runtime | 32777 | 5 | 5e413e46f402082c45c46104b951a27c1b364767a6ba4717b2ae71a841db5640 |
| MSVC | SDK | 139150 | 48 | f792ad3379a96b376bf2954ef0aba3fd2ee58429f478d18e064a75a6fc0f928c |
| MSVC | Complete | 363746 | 77 | 308284c0e04c54dd08745cc5ad9aa01f04b008f171d2254bae996a2e90021b66 |
| GCC | Runtime | 22771 | 5 | d452138abd02768883b15c818c048282c1bab2a6ca12459d9d4056dad47bbcec |
| GCC | SDK | 54088 | 48 | 3c589bafb58a810cf365f0a77312ff6ccb1140cd96e88fcdf2b4b48900bdb837 |
| GCC | Complete | 235026 | 77 | d63a2d837a07b77e437e49b1b91941037b3e02894432f47648de5b225289c204 |
| Clang | Runtime | 21166 | 5 | 00df3c9c275dc2e32f4aaf273e90de378473c7b6194d9b9a666932868e999d47 |
| Clang | SDK | 52857 | 48 | 6f3705d9c28269e631f27b632b879298d367dcfd1fef71e434ae3cdbcf8c299d |
| Clang | Complete | 232783 | 77 | 49486d4fd608b2051f890e259b37c0f8034856037bf4bbcbcaaed7040d5d3804 |
| MSVC library-only | SDK | 139171 | 48 | ca3a398a9e9badee9dbfabd7d9e22bd8e75b1215279b5c7a060d662dffe47b98 |
| GCC library-only | SDK | 54085 | 48 | b62fe50b278b35bddf11f5c4cdeb0a50928530c8bf30186911ff312daa5a1a1a |

Windows archives use ZIP; Linux archives use TAR.GZ.
The measured compiler versions were MSVC 19.51.36260.0,
GCC 16.2.1 and Clang 22.1.8. The eleven archives contained
486 regular-file entries in total and occupied 1,347,620 compressed
bytes. Library-only SDK archives contain no standalone application.

The source inventory contains sixteen changed paths, including one
new canonical document. All twelve Round 36 decision identifiers
and 104 project Mermaid blocks were verified by inventory. Counting
diagram blocks does not establish their individual rendering.

Cumulative Task 039 local qualification:

| Evidence | Passed |
| --- | ---: |
| Ordinary CTest executions | 1078/1078 |
| Installed SDK CTest executions (included above) | 26/26 |
| Instrumented CTest executions | 105/105 |
| Total CTest executions | 1183/1183 |
| Benchmark runs | 6/6 |
| Timing samples | 777/777 |
| Allocation series | 111/111 |
| Positive instrumentation controls | 3/3 |
| Integrated packaging operations | 5/5 |
| Qualified local archives | 11/11 |

Packaging consumer and CLI checks are separate from CTest totals.
No final M03 reproducibility claim is made. Task 040 qualifies and
consolidates the milestone.

## 10. Technical decisions

| ID | Decision |
| --- | --- |
| DR-36-01 | Establish controlled delegation, restriction and issuer-controlled revocation for the existing exact native protected-operation/requirement grant within the trusted synchronous boundary. Preserve Task038 admission, mapping, error precedence, sticky refusal, ownership and direct native/effect-free paths. No ambient authority, authentication, hostile native isolation, distributed or persistent tokens. |
| DR-36-02 | Preserve existing AuthorityGrant::Issue as an explicit trusted direct issuance path with its previous semantics: no new delegation right, expiry or issuer revoker is implied. Add an explicit controlled issuance path producing a move-only held grant and a separate move-only revocation capability. A default or moved-from grant carries no authority. The requester cannot upgrade a direct grant into controlled authority or mint a root; trusted host issuance remains a contract, not authentication. |
| DR-36-03 | Represent a controlled grant by a stable independently owned private state node with exact immutable operation/requirement association, restrictions and a monotonic revoked state. A separate revoker controls only its node; possession/borrowing of a grant does not confer revocation rights. Use standard shared ownership internally for node lifetime, without exposing public copyable authority or owning the target/borrowed definitions. No global registry. |
| DR-36-04 | Explicit delegation from a currently applicable controlled grant may derive a child for the same exact operation and requirement only. The child retains a strong link to its parent, has independent revocation state, and is returned with its own revoker to the authorized delegator. Parent authority is not consumed. Delegate only within an explicitly granted remaining-depth budget; child budget <= parent budget minus one, default child budget zero. Reject exhausted or excessive delegation and attempts to change association. Propose a technical maximum of 64 delegation edges, host selects any smaller limit, root default zero; iterative checks and bounded ownership-chain destruction. This is a versioned implementation limit, not a universal architectural permission hierarchy. |
| DR-36-05 | Support optional monotonic steady_clock expiry for controlled grants. No deadline means no time restriction at that node; child without an explicit deadline inherits parent deadline, explicit earlier/equal deadline accepted, later than parent's finite deadline refused. At now >= deadline authority is no longer applicable; expiry is not a revocation action or wall-clock/persistent timestamp. Production checks use a trusted monotonic clock, not requester-supplied time. Deterministic expiry tests use expired deadlines or a private controlled time seam if required; no sleep-dependent boundary test. |
| DR-36-06 | Restriction in this increment means attenuation of an exact indivisible grant via delegation depth, expiry and explicit selection of a subset of grants for a scope. A borrowed subset neither modifies source grants nor creates persistent authority; an independently held restricted child needs explicit delegation. No cross-resource/requirement substitution, implicit permission hierarchy, combining grants to derive broader rights, arbitrary predicate language, quotas or input-specific filtering in Task039. Additional grant requires independent authorized issuance. |
| DR-36-07 | Revocation is explicit, irreversible and idempotent on a controlled node, and invalidates that node and every descendant through live ancestor checks. A revoked child does not revoke parents or siblings. No implicit revocation merely from moving/destroying a grant or destroying its revoker; dropping the final revoker relinquishes that control, while surviving ancestor revokers and expiry remain effective. No global epoch, descendant registry or resource closure/rollback promise. |
| DR-36-08 | Preserve exact association identity and external lifetime obligations for operation, declarations, requirements, scope arrays and callback state. Child nodes retain ancestor state independently of the original grant object; moving a grant invalidates the source object but does not revoke descendants; moved-from revokers are invalid. No address reuse or target replacement behind a live association. External synchronization is mandatory; no concurrent revocation, asynchronous cancellation or data-race guarantee is established. |
| DR-36-09 | Keep Matches structural and HasValue presence-only; introduce a pure current eligibility check combining exact association, non-revoked ancestor chain and unexpired restrictions. All existing authority gates must use eligibility rather than Matches alone, including standalone CheckAuthority and EffectBindings::CheckGrants. Scan past absent/revoked/expired candidates to find another independently applicable grant; an invalid candidate does not poison an otherwise sufficient scope. No target callback if grant coverage is missing. Preserve existing all-of semantics and check all requirements before any target observation. |
| DR-36-10 | At preflight and effect-time, recheck current grant coverage after trusted target observations and before allowing the effect, with no intervening callback before native execution. Reentrant revocation/expiry during a target observation must prevent an otherwise successful check from authorizing the effect. Host admission/property evidence remain independent; if later validation revokes authority, the next effect-time gate refuses. Missing/revoked/expired or excessive delegation authority yields permission_denied; malformed policy/association uses invalid_argument or existing structural error; absent revoker uses InvalidState. Preserve Admission/Execution phases, first sticky enforcement refusal, existing business-error precedence and RAII. No interruption of an already-entered native operation or undo of prior effects/disclosed information. |
| DR-36-11 | Use standard C++23 facilities and bounded iterative ancestry checks, with no registry or cached allow decisions. Existing direct path retains no mandatory heap allocation for a grant/scope; controlled root/child creation may allocate shared state once per node; repeated checks, revocation and invocation without owned outputs target zero additional allocations. Measure actual layout, allocations and latency by depth/scope, do not promise ABI or optimize speculatively. |
| DR-36-12 | Qualify controlled issuance, absent/moved-from grants and revokers, exact association, independent roots, explicit depth/expiry attenuation, child/sibling/ancestor revocation, lifetime and deterministic boundaries, multiple candidates, conjunctive scopes, reentrant revocation at effect gate, nested invocation and real independent resources, no implicit propagation/rollback, preserved direct/native/effect-free paths, installed SDK, benchmarks, sanitizers, English canonical docs and distributions. No dependency/version bump. Task040 consolidates M03 including reproducibility qualification. |

## 11. Qualification boundary

The mechanisms require trusted host callbacks and external
synchronization. No concurrent revocation guarantee, authentication,
hostile native isolation, distributed or persistent authority,
general filesystem confinement, automatic cancellation, transaction
rollback or final milestone reproducibility guarantee is established.
The published version at Task 039 was 0.1.0. See the
[M03 qualification](dynamic-foundation-qualification.md) for integrated
evidence and the [roadmap](roadmap.md) for current status.

## 12. References

- [Authority Enforcement](authority-enforcement.md)
- [Initial Authority and Protected Access](initial-authority.md)
- [Dynamic Invocation](dynamic-invocation.md)
- [Dynamic Contracts](dynamic-contracts.md)
- [Operational Architecture](operational-architecture.md)
- [SDK Integration](sdk-integration.md)
- [Implementation Roadmap](roadmap.md)
