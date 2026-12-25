# Composition and recursive extension qualification

> **Historical context:** This record documents M07 at its original qualification stage.
> Version statements, results and limitations below describe that historical stage, not the current release.
> For current status, see the [roadmap](roadmap.md).

Task 080 is the integrated M07 development candidate 0.6.0. The official
release remains v0.5.0 until separately approved and published.
The qualified scope is representative trusted-native interoperability
on Windows and Linux, not arbitrary composition of untrusted modules.

## Continuous SDK scenario

```mermaid
flowchart TD
    A["Independent C module packaged as UEPK"] --> B["Selected loader / digest / native ABI"]
    B --> C["Activate, publish and hold lease"]
    C --> D["Actual native scalar output"]
    D --> E["Typed conditional and nested repetition"]
    E --> F["Selected executor / joined worker"]
    F --> G["Explicit four-byte representation / selected codec"]
    G --> H["Bounded request and reply / EOF"]
    H --> I["Selected restrictive authority policy"]
    I --> J["Observed protected resource update"]
    J --> K["Release result and lease / retire module"]
```

The existing independent extension-loading consumer runs this chain
with independently compiled static mechanism providers and a separately
built C module. It observes native outputs 42 and 44 from input 41 and
43. A typed conditional keeps values below 43 or doubles the other
branch; nested repetition increments twice; the selected executor
increments once on an actual joined worker. The host explicitly maps
the resulting bounded integer to four little-endian request bytes; the
independent responder reverses the bytes; the returned big-endian
value is decoded, validated and passed through stable trusted target
state to the typed protected resource effect. The effect records
the actual received integer (45 or 91) independently of success claims.
The expected values are test oracles, not data injected between stages.

The loader lease remains live throughout; result owners are destroyed
before retirement. The pure executor and interaction carry no grant
or effect scope. The authority policy only selects held grants; existing
protected invocation and effect-time authorization remain mandatory.
Each selected point is explicitly discovered and resolved by identity.
Host-mediated data conversions are narrow test adapters, not general
semantic conversion or automatic authority propagation.

Adversarial controls exercise wrong digest and malformed packages,
stale provider membership, invalid recursive limits, cooperative stop
during worker execution, expired deadline, unsupported isolation,
partial transfer cancellation, mismatched correlation, empty policy
selection, revoked ancestor and ignored effect-time refusal. Earlier
failure prevents any authority-policy or resource invocation; protected
refusal retains nested invocation failure and observed progress. No
automatic rollback, retry or detached work is introduced.

## Exit criteria and qualification traceability

| Exit criterion | Historical qualified evidence | Integrated candidate evidence |
| --- | --- | --- |
| Dynamic compatible invocation | [071](https://github.com/GProcess/universal-engine/pull/68#issuecomment-8012975456), [072](https://github.com/GProcess/universal-engine/pull/69#issuecomment-8014000894) | Native scalar used in runtime-built typed composition; Q-18 |
| Conditional control and repetition | [073](https://github.com/GProcess/universal-engine/pull/70#issuecomment-8020889780) | Both branches, two iterations and invalid limits; Q-18 |
| Data, authority and lifetime | [071–074](https://github.com/GProcess/universal-engine/pull/71#issuecomment-8022744700), [079](https://github.com/GProcess/universal-engine/pull/76#issuecomment-8030026301) | Owned results, explicit conversions, lease and no scope widening; Q-19 |
| Reusable composed behavior | [074](https://github.com/GProcess/universal-engine/pull/71#issuecomment-8022744700) | Nested reusable root, independent direct control reference; Q-19 |
| Custom extension point | [075](https://github.com/GProcess/universal-engine/pull/72#issuecomment-8023495739) | Discover and resolve specialized providers; stale selection refusal; Q-20 |
| Extension-provided loader | [076](https://github.com/GProcess/universal-engine/pull/73#issuecomment-8027041658) | Actual envelope provider, integrity and native admission; Q-21 |
| Further extension through loader | [076](https://github.com/GProcess/universal-engine/pull/73#issuecomment-8027041658) | Native ABI, activation, publication, scalar invocation and retirement; Q-21 |
| Additional execution mechanism | [077](https://github.com/GProcess/universal-engine/pull/74#issuecomment-8028070981) | Selected deferred worker, cancellation, joined termination; Q-22 |
| Interaction and authority mechanisms | [078](https://github.com/GProcess/universal-engine/pull/75#issuecomment-8029132295), [079](https://github.com/GProcess/universal-engine/pull/76#issuecomment-8030026301) | Real bounded exchange, policy-selected scope and observed protected effect |
| Recursive mandatory protection invariants | [074](https://github.com/GProcess/universal-engine/pull/71#issuecomment-8022744700) and all four adapter receipts | Integrated negative controls and independent effect-time enforcement |

## Measurement and qualification boundaries

The existing loading benchmark pairs fixed checked native loading and
selected point loading, with identical staged artifact and native
checks. Each of its seven pairs now completes the downstream scenario
with real activation, leased invocation and retirement. The fixed path
uses directly checked scoped control plans; the mediated path uses
recursive composition. Both use the selected executor, codec and
authority adapters downstream. This comparison isolates loading and
composition differences rather than claiming an entirely direct
equivalent for every mechanism. Existing per-mechanism paired
benchmarks cover the other adapters and native phases independently.

Separate Release timing and allocation executables report each
conditional, repetition, deferred, interaction and authority/effect
phase; setup excluded, copied scalar results and output destruction
inside the measured operations. Allocation statistics are calling-thread
only and do not account for worker or OS resources; cross-thread
allocation/free balance is not inferred. No hard resource or latency
guarantee and no general reproducibility claim. Native staging/loading
is measured separately, not silently included in a downstream number.

Full exact-candidate CI, sanitizer, configuration, benchmark, installed
and extracted SDK and distribution qualification is mandatory. The
version transition requires full exact-main fallback under INT-01.
Independent archive audit and exact-main release provenance remain
required. Qualification receipts in the task PR supply actual results;
this document describes scope and expected evidence, not a passing
result. No tag or release authorization.

## Remaining pre-V1 limitations

No general textual language, arbitrary protocol interoperability,
untrusted native fallback, automatic permission issuance, transparent
distributed scheduling, hard native resource guarantees or automatic
rollback. Representative local trusted-native interoperability does
not establish arbitrary recursive extension or all V1 obligations.
M08 requires its own approved plan, coverage/security and dependency
audit, compatibility stabilization and release qualification.

See [Roadmap](roadmap.md), [Recursive Composition](recursive-composition.md),
[Extension-provided Loading](extension-provided-loading.md),
[Extension-provided Execution](extension-provided-execution.md),
[Extension-provided Interaction](extension-provided-interaction.md) and
[Extension-provided Authority](extension-provided-authority.md).
