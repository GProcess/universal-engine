# Isolation contracts and admission

Task 064 defines an optional portable C++23 contract in
`ue/isolation/Admission.hpp`. The mandatory core and the trusted
[external process](external-process.md) and
[external session](external-session.md) APIs remain unchanged.
There is no native isolation backend or untrusted execution API in this task.

## Required protection profile 1.0.0

A request defaults to untrusted, denies all direct resource access and
requires all eight guarantees. Missing identities or required positive
limits make the default request invalid. Trusted classification is
explicit and does not waive any requirement of this isolation profile.
Ordinary trusted launch remains a separate contract.

| Guarantee | Required meaning for a backend implementing this profile |
| --- | --- |
| PreExecution | Establish and verify the protections before subject code executes. |
| PinnedLaunch | Bind the exact executable, launch plan and prepared native resources; no path-only recheck. |
| RestrictedPrivileges | No ambient elevation, privileged token or unauthorized authority. |
| RestrictedResources | Deny direct access outside the explicit profile and mediate only approved categories. |
| ControlledInheritance | No unapproved native resources inherited by the subject. |
| ControlledEnvironment | Explicitly admitted environment and bootstrap, including dependencies. |
| EnforcedLimits | Actual enforcement of every specified consumption limit. |
| DescendantContainment | Preserve restrictions for the whole admitted process tree. |

The version and bit set are independent of the product version. Unknown
versions, required bits or access categories are refused. No automatic
fallback, weakening or replacement with trusted launch is allowed.

Access categories are filesystem, network, process, device and IPC.
A zero mediation mask denies them all, except the exact separately
admitted executable/bootstrap resources and mandatory internal
operations needed by a qualified native profile. A set bit permits
requesting host mediation only; it is not an authorization for a
specific operation, a native access grant or a way to inherit ambient
authority. Each effect still requires the existing host authority.
General direct grants and their enforcement are deferred.

Limits explicitly specify maximum aggregate memory bytes, CPU time in
milliseconds, elapsed wall time in milliseconds, concurrent process
count and open native resources, and writable storage bytes. The first
five must be positive; zero writable storage prohibits subject writes.
These are requested hard ceilings, not observations or advisory targets.
Backends must define and qualify exact accounting and enforcement
semantics, including descendants; unsupported ceilings cause refusal,
not silent approximation. An elapsed wall-time limit does not promise
instantaneous native cleanup.

## Staged admission and evidence

```mermaid
flowchart TD
    R["Owned request snapshot"] --> A["Initial host authority"]
    A --> C["Capability compatibility"]
    C --> P["Owned simulated preparation"]
    P --> V["Verify exact bound evidence"]
    V --> F["Renew host authority"]
    F --> E["Reverify same preparation and revision"]
    E --> S["Diagnostic simulation receipt"]
    P --> X["Release on refusal or success"]
    V --> X
    F --> X
    E --> X
```

The host supplies nonzero 32-byte artifact and launch-plan identities.
They represent the exact executable and complete launch specification,
including arguments, environment, dependencies and resource selection.
This contract does not hash files, authenticate identities, pin paths or
claim that comparing two caller-supplied values proves integrity.
The enforcing backend must establish those facts for the actual
launch. A successful simulation supplies no native evidence.

Capabilities describe what a backend claims to support; they never
establish protections for an instance. A move-only preparation owns
the simulated preparation until cleanup. Verification must bind the
whole request, establish every required guarantee, identify the
preparation and environment revision, and confirm the exact preparation
is pinned. Final verification must reproduce the first evidence after
renewed host authority. Changed evidence, missing guarantees, missing
callbacks, backend errors or unknown values fail closed with structured
phase, reason, missing-mask and native error fields. The backend and
callbacks must be trusted, synchronous, nonthrowing and serialized by
the caller; they may not retain or mutate the borrowed request.
Preparation destruction must release all simulated resources.

SimulateAdmission returns only a diagnostic SSimulatedAdmission receipt.
It accepts no launch callback, releases preparation before returning,
and cannot authorize or perform native execution. A successful simulated
receipt is not a transferable permit. Tasks 065 and 066 must implement
native verification and a final non-bypassable verify-and-launch
transition on the very same owned preparation, with current authority
and immutable native identity. A separated check followed by reopening
a path or using a stale receipt is insufficient. Neither the old trusted
launch path nor a simulation result may serve as fallback.

## Qualification

The independent installed SDK consumer checks defaults, unknown
versions and bits, every missing guarantee at request/capability/evidence
stages, explicit mediation, both trust classes, authority refusal at
both gates, native-style errors, mismatched artifact, launch plan, trust, limits or
access policy, missing preparation/revision, unknown guarantee, unpinned
evidence, final missing guarantee and changed environment/preparation,
and single cleanup of a move-only preparation. No test starts a
program or claims native confinement. Full applicable integration
qualification remains required. Separate Release timing and allocation
programs compare seven alternating batches of 16,384 successful simulated
admissions with a direct fixed-fixture composition in a separate translation
unit, with IPO disabled. Both validate the exact request, both authority gates,
capabilities, two evidence receipts and cleanup; the specialized reference
omits general structured refusal diagnostics. Both paths must show zero
measured C++ allocations, with an explicit positive allocation control.
Backend preparation failure is tested independently; native costs and
actual enforcement are not measured by this workload.

Identity validation reduces all 32 bytes. Tests independently construct
requests missing either identity, verify the zeroed launch-plan input,
and exercise a nonzero byte at every identity position through admission.

## Separate native profiles

The caller can explicitly select the [Windows LPAC profile](windows-lpac.md)
or the [Linux native profile](linux-native-isolation.md) when its
documented protections meet the application requirements. The profiles
use distinct request and receipt types. Neither satisfies or replaces
the strict portable profile. If the caller requires that profile,
refuse an unsupported launch. Never fall back to trusted execution.
