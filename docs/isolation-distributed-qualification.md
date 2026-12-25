# Isolation and Distributed Interaction Qualification

> **Historical context:** This record documents M06 at its original qualification stage.
> Version statements, results and limitations below describe that historical stage, not the current release.
> For current status, see the [roadmap](roadmap.md).

Task 070 integrates the approved M06 scope after the exact candidate-specific
evidence is recorded. Development candidate: 0.5.0. Official publication
remains separately authorized. Technical contract versions do not change.

## Continuous representative interaction

```mermaid
flowchart TD
    C["Independent remote client"] --> T["TCP / TLS 1.3 / explicit peer identity"]
    T --> H["Executing instance: protected scalar invocation"]
    H --> P["Trusted independent external producer / local IPC"]
    P --> E["Host-only protected effect / separate grant"]
    E --> R["Local framed resource session / separate grant / byte budget"]
    R --> F["Host-owned test file"]
    F --> R
    R --> E
    E --> P
    P --> H
    H --> C
```

The optional remote SDK consumer now drives the existing external-session
producer, independently built without UE headers or linkage. The executing
instance provisions its own fixture file and owns each admission and grant.
The test-only trusted fixture directory establishes explicit identities;
no secret keys or host file paths are exchanged on the remote wire.

The good scenario negotiates the exact remote contract and invokes a scalar
request (41). The host launches the trusted external producer and resolves
its independently described pure and protected contributions. The pure
result is 42. A protected producer request without the host's grant is
refused before producer invocation. With a distinct grant, the producer
requests a scalar effect. The host opens a file-read operation and mediates
it via a local framed resource session, with another explicit grant.
Missing authority leaves the read session unused; the authorized request
returns one byte (41). A second request is refused because the single-byte
budget is exhausted. The producer's protected result is 42 and returns to
the remote caller. The producer marker SHIIE and exact effect counts
establish actual execution and no repeated effects.

Integrated missing-grant and revoked-grant scenarios prove the producer is
not started; same-session replay produces one invocation only. Cancellation
after the protected effect produces an indeterminate outcome, not a retry
or rollback. The original 17 remote process scenarios, local instance
scenarios, native process, resource and isolation controls remain required.
The integrated producer is trusted, not an untrusted program masquerading
as a confined subject. Windows and Linux native confinement are verified
separately by their established independent fixture controls.

## Nine M06 exit criteria

This is a test/evidence map, not an assertion that the current candidate
has passed. The Task 070 PR records exact current receipts.

| Exit criterion | Contracts and required evidence |
| --- | --- |
| External process participates in compatible interactions | [Process](external-process.md), [external session](external-session.md), independent producer discovery and invocation; continuous scenario |
| Confinement before untrusted execution | [Admission](isolation-admission.md), [Windows LPAC](windows-lpac.md), [Linux native profile](linux-native-isolation.md), separate admission and native fixture checks |
| Prohibited resource access effectively prevented | Platform-specific denied file/network/process probes and [resource control](resource-control.md); never infer one platform's protections from another |
| Required resource limits enforced | Native Job Object and Linux resource limits; resource-control positive and budget-denial scenarios; integrated one-byte read budget |
| Refusal if necessary protections unavailable | Admission negative controls, unsupported environments and missing policy/evidence; no weaker fallback |
| Independent cooperation without mandatory central coordination | [Local instances](local-multi-instance.md), independent identities and explicit authentication; no mandatory central registry |
| Representative remote communication operational | [Remote interaction](remote-distributed-interaction.md), TCP IPv4/IPv6, TLS 1.3, explicit trust, pin and contract, integrated producer/mediated effect |
| Interruption preserves uncertainty semantics | External session, local instance and remote instance failures, integrated post-effect cancellation, no automatic retry |
| Applicable failure containment demonstrated | Process exit and cleanup, native protection, resource budget and closure, remote disconnect and duplicate refusal |

Historical implementation PRs: [54](https://github.com/GProcess/universal-engine/pull/54),
[55](https://github.com/GProcess/universal-engine/pull/55),
[56](https://github.com/GProcess/universal-engine/pull/56),
[57](https://github.com/GProcess/universal-engine/pull/57),
[59](https://github.com/GProcess/universal-engine/pull/59),
[60](https://github.com/GProcess/universal-engine/pull/60),
[61](https://github.com/GProcess/universal-engine/pull/61),
[63](https://github.com/GProcess/universal-engine/pull/63) and
[64](https://github.com/GProcess/universal-engine/pull/64).
The last task closure records an MSVC sanitizer process-exit assertion that
did not reproduce on same-revision retry. Task 070 retains the probe and
adds diagnostic output; no root-cause fix is claimed.

## Qualification and boundaries

The continuous scenarios are additional cases within ue.remote_instance
and the installed/extracted SDK remote consumer, including sanitizer runs.
They do not change the required CTest inventory. The established native
Windows x64 MSVC and Linux x64 GCC/Clang Debug/Release, optional builds,
sanitizers, phase-specific paired timing and allocation programs and normal
and library-only distribution qualification remain mandatory. No aggregate
benchmark is introduced because no new production mechanism is added.
Existing reference workloads, positive allocation controls, limits and
failure injection remain required. Shared runner observations are not
controlled platform comparisons; C++ operator tracking does not cover
OpenSSL's internal allocations or kernel resources. Independent audits of
actual distribution bytes are required on both integration phases.

The remote profile is optional; the core and normal application do not
require OpenSSL. Loopback exercises the actual network stack across
independent processes but does not establish real cross-host deployment or
WAN performance. Platform-specific confinement is limited to the approved
profiles, available environment and explicit evidence; no general sandbox,
distributed consensus, automatic discovery or universal confinement is
claimed. No race-freedom or universal memory-safety claim follows from
sanitizer success.

Candidate integration and local official release qualification are distinct.
The current official version stays at 0.4.0 until an explicitly authorized
publication of the separately qualified 0.5.0 artifacts.
