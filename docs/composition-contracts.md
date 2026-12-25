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

## Installed structural composition declarations

Include ue/composition/CompositionDefinition.hpp. The declarations
belong to ue::composition. EPortRole contains CompositionInput,
CompositionOutput, NodeInput and NodeOutput. NoNode is inline
constexpr size_t equal to numeric_limits<size_t>::max().

| Aggregate | Public members |
| --- | --- |
| SCompositionLimits | size_t MaxNodes, MaxConnections, MaxPorts, MaxIdentifierBytes, MaxProperties. |
| SNodeSpec | string_view Name, ContractView Contract. |
| SPortReference | EPortRole Role, string_view Node and Port. |
| SConnectionSpec | SPortReference Source and Target. |
| SCompositionNode | Owned string Name, borrowed ContractView Contract. |
| SResolvedPort | EPortRole Role, size_t Node and Port. |
| SCompositionConnection | SResolvedPort Source and Target. |

CompositionDefinition owns copied names and resolved connections,
borrowing exact contracts. It is noexcept move constructible, not
copyable, assignable or default constructible. Moving marks the source
invalid.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Static TResult<CompositionDefinition> from ContractView interface, spans of const SNodeSpec and SConnectionSpec, and explicit SCompositionLimits. |
| HasValue | noexcept bool, structural validity flag. |
| Interface | noexcept optional ContractView; absent for moved-from definition. |
| Nodes, Connections | noexcept spans of const owned elements on const lvalues, empty if invalid; const rvalue overloads deleted. |
| CheckBinding | size_t node, const ContributionBinding&; noexcept TResult<void>. |

Create charges supplied limits, checks exact association and declaration
coverage, canonical unique node names, port roles and types, required
presence, single incoming link per sink and acyclicity. Size excess is
value_too_large, duplicate nodes or sinks AlreadyExists, invalid
structure invalid_argument, unsupported associations or coverage
operation_not_supported. Lookup/association errors propagate. Creation
may allocate and throw. CheckBinding returns InvalidState for invalid
definition, NotFound for out-of-range node, operation_not_supported
for distinct requested facets, otherwise delegates binding checks.
No callbacks, resolution, schedule, grant or behavior are established
by the structural graph. Borrowed definitions must remain stable.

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
