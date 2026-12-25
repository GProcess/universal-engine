# Composition contracts

Task 071 introduces an optional native structural model. It does not
execute a graph, replace direct invocation, resolve a catalog, schedule
work, issue authority or introduce a language/runtime.

## Definition and interface

`ue/composition/CompositionDefinition.hpp` reuses a borrowed, exact
`ContractView` for the composite interface and for each requested
node contract. Existing contract identities and versions remain the
source of semantics. `SNodeSpec` and `SConnectionSpec` are temporary
construction views. Nodes have unique local canonical names; named
ports identify exact signature entries, with distinct composite and
node input/output roles.

```mermaid
flowchart LR
    I["Composite input: input"] --> A["first: input"]
    A --> B["first: output"]
    B --> C["second: input"]
    C --> D["second: output"]
    D --> O["Composite output: output"]
```

Construction checks all role and name associations, exact native
representation identity, presence and one producer per required sink.
Optional sinks may be unconnected; optional-to-required is refused.
A source may feed multiple read-only sinks. No implicit default,
conversion, copying, merging or mutation is introduced. Use explicit
operations for conversions. A composite input may directly feed an
output. Independent nodes are allowed. A bounded nonrecursive cycle
check rejects self-links and cycles; dependency order does not imply
permission for parallel execution or arbitrary effect order.

`CompositionDefinition` owns node names and resolved structural
connections (role, local node index and signature port index).
External ports use NoNode. The definition is move-only, nonassignable,
with const lvalue spans; a moved-from owner is invalid. No pointers to
construction strings or spans are retained. The borrowed signatures,
conditions, declarations, representations and their owners must remain
stable and alive. This is native trusted object lifetime, not a way to
validate dangling pointers or to pin modules automatically.

## Validation, limits and bindings

The caller explicitly provides node, connection, total port, identifier
byte and declaration property budgets. Ports and properties are counted
per interface/node occurrence; identifier bytes include examined
contract IDs, property IDs, port names, node names and supplied link
references. Budgets are checked before structural allocation and
subtracted with overflow-safe arithmetic. Ordinary native allocation
failure retains existing exception-boundary semantics. Name lookup and
duplicate checking use bounded linear scans; cycle traversal uses
linear scratch space in node/edge counts. No callbacks or content
validators execute during construction.

`CheckBinding` checks the selected local node against an explicit
existing `ContributionBinding` with the exact requested signature and
facets. It rechecks structural binding associations, not availability,
admission, authority or execution. There is no implicit lookup,
substitution or repair.

For an explicit execution order and owned intermediate values,
see [sequence composition](sequence-composition.md). Keep borrowed inputs
and owned outputs live through all dependent calls. The engine does
not clone them implicitly.

## Effects and authority

The composite and each requested node must declare complete effect
and authority coverage. The composite must conservatively contain
every child effect and authority requirement of the same kind and
identity, with at least the child's support, verification and
enforcement obligations. Verification and enforcement are distinct.
Declarations are not grants or proof of enforcement; guarantees are
not synthesized from children. Preserve separate assessment, admission
and effect-time resource-owner authorization on each actual invocation.
Unknown, incomplete or weaker coverage refuses construction. No retry,
rollback, compensation or execution outcome is implied.

## Qualification

The native composition consumer checks a two-node graph, pass-through,
fan-out, exact binding, moved owner, invalid names/roles, presence,
cycles, incompatible associations, limits and effect/authority
coverage. It is also independently compiled and executed from the
relocated and extracted installed SDK. All existing platform
qualification remains applicable.

Paired timing and C++ allocation executables compare a specialized
fixed chain check with creation/destruction of an owned, generic
validated definition for 1, 16 and 128 nodes. Both verify their
expected result; fixture construction is outside measurement. The
reference is deliberately topology-specific and not a general DAG
implementation. Timing uses seven samples after warmup and no arbitrary
threshold. The allocation executable includes a positive control and
checks balanced allocations. No runtime composition execution or
allocator-internal/platform allocations are measured.
