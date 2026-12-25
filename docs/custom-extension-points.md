# Custom extension points

Task 075 introduces an optional trusted-native extension-point catalog.
A point describes the versioned contract for receiving contributions.
It is not a loader, executable endpoint, authority issuer or mandatory
global registry. A contribution can introduce several points, and
compatible providers can associate with more than one point.

| Selected contribution | Host responsibility |
| --- | --- |
| [Loading](extension-provided-loading.md) | Verify the returned artifact and control staging and native admission. |
| [Execution](extension-provided-execution.md) | Own the pending worker and renew admission before releasing it. |
| [Interaction](extension-provided-interaction.md) | Own the directional streams and check the exchange. |
| [Authority](extension-provided-authority.md) | Check the selected subset of live grants and enforce authority at the effect. |

```mermaid
flowchart TD
    O["Introducing contribution"] --> P["Versioned point definition"]
    H["Explicit host policy"] --> A["Scoped registration and association"]
    P --> A
    C["Compatible contribution"] --> A
    A --> R["Discovery and existing resolution"]
    R --> B["Point binding with scope and registration identities"]
    B --> V["Current state and host admission"]
    V --> I["Existing typed native / protected invocation"]
```

## Interfaces and lifetime

`ue/extension/ExtensionPoints.hpp` defines SPointDefinition, PointCatalog,
PointHandle, PointBinding and the explicit admission policy. The point
uses an open ExtensionPointId, independent numeric version and the
existing canonical ContractView. Stable definitions are caller-owned.
The noncopyable catalog holds bounded point and association lists, not
provider objects or module leases. Scope tokens retain an opaque shared
identity, not the catalog or definitions. Registration serials are
never reused within a scope; exhaustion refuses new registration.

Registration requires explicit host approval. Association requires
direct compatible canonical contract facets, a valid availability value
and a distinct provider identity/version within the point. Metadata
discovery has no behavior callback. Resolution reuses the existing
candidate eligibility, exact and automatic resolution and mandatory
property assessment. A resolved binding is not execution permission.

```mermaid
stateDiagram-v2
    [*] --> Associated: admitted association
    Associated --> Unavailable: admitted availability change
    Unavailable --> Associated: admitted availability change
    Associated --> Withdrawn: admitted withdrawal
    Unavailable --> Withdrawn: admitted withdrawal
    Withdrawn --> [*]
```

Withdrawal closes new admission; subsequent association of the same
descriptor gets a distinct serial. Point removal refuses while any
association remains. Existing binding tokens cannot revive a retired
association or select a different scope. Previously returned owned
invocation results remain owned, subject to original referenced
external value lifetimes. Metadata snapshots are borrowed and must not
outlive their definitions. Hosts using dynamically loaded providers
must hold the applicable leases and enforce the existing quiescence
and trust rules; the catalog does not acquire or release modules.

## Consumption and security

Consume is a synchronous trusted typed adapter boundary. It validates
scope and serial before touching borrowed binding data, checks current
availability and associations, and requires explicit current host
admission. The host policy checks live owner/provider state and trust;
origin metadata is not evidence. The typed callback cannot bypass
specialized protection or retain the structural binding for later use.
Invoke and InvokeProtected additionally use the existing independent
invocation admission, mandatory property, argument, output and effect
gates. Explicit authority is passed to the protected endpoint, never
supplied by the point. These are native contracts, not confinement
against malicious in-process code.

The caller externally synchronizes access and keeps definitions,
callbacks, input values and required module leases live and stable.
Mutations, resolution and nested consumption of the same catalog are
refused during its callbacks; read-only discovery is permitted. Callback
exceptions propagate and release the guard. No new ABI, scheduler,
loader, untyped payload cast or mandatory dependency is introduced.

See [SDK integration](sdk-integration.md),
[Contribution registration](contribution-discovery.md),
[Resolution and binding](resolution-binding.md) and
[Extension lifetime](extension-lifetime.md).

The paired benchmark compares prepared invocation through a fixed
single association against mediated consumption of a resolved binding.
Registration, discovery and resolution setup are excluded from both
measurements. The direct reference checks current definitions and the
same host and invocation policies, without a dynamic association list.
