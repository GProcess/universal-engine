# Dynamic data and sequence composition

Task 072 executes an already validated [composition](composition-contracts.md)
through existing synchronous native invocations. It introduces no new
scheduler, language, dependency, grant, authority source or endpoint
resolution mechanism.

## Ordered plan

`ue/composition/SequencePlan.hpp` owns the explicit step list, borrowing
the validated definition and stable exact bindings, native or protected
endpoints, and scope arrays. The step list is a permutation of all local
nodes; each data dependency must point from an earlier step to a later
one. Independent operations have caller-selected order. Construction and
structural preflight execute no callback. No automatic parallelism or
catalog lookup occurs.

```mermaid
flowchart TD
    D["Validated definition + explicit step order and bindings"] --> P["Structural preflight"]
    P --> A["Outer admission, mandatory properties, input conditions"]
    A --> N["Node admission and existing invocation"]
    N --> O["Retain owned outputs"]
    O --> B{"Next node?"}
    B -->|Yes| N
    B -->|No| R["Validate composite output and conditions"]
    R --> S["Move-only result"]
```

The plan checks exact selected associations before effects. A normal
endpoint cannot handle declared effects or authority requirements.
Protected endpoints use their supplied authority scope and the existing
InvokeProtected path, including resource-owner effect-time checks.
Both require an explicit node admission callback; outer admission
and assessment are independent. None of these structural checks
establishes runtime availability, authority or trust.

## Installed ordered sequence declarations

Include ue/composition/SequencePlan.hpp.

| Declaration | Public fields or call shape |
| --- | --- |
| SNativeSequenceEndpoint | Const InvocationEndpoint reference wrapper Endpoint and SInvocationPolicy Policy. |
| SProtectedSequenceEndpoint | Const ProtectedInvocationEndpoint reference wrapper Endpoint, AuthorityScopeView Authority and SProtectedInvocationPolicy Policy. |
| SSequenceStep | size_t Node, const ContributionBinding reference wrapper Binding, variant of the two endpoint descriptors. |
| SequenceAuthorityScopes | span<const AuthorityScopeView>, one per node index. |
| SequenceAdmissionOperation | Function pointer TResult<void>(const CompositionDefinition&, ArgumentSequenceView). |
| SSequencePolicy | Admit and AssessProperty callbacks default null, SArgumentValidationPolicy Arguments default empty. |
| SSequenceControl | stop_token Stop default empty, OptionalDeadline Deadline default absent. |
| ESequencePhase | Preflight, Admission, MandatoryProperties, BeforeExecution, Boundary, NodeInvocation, AfterExecution. |
| SSequenceFailure | Phase, error_code Error, size_t CompletedNodes and Node, optional SInvocationFailure Invocation. |

SequencePlan owns copied step entries but borrows the graph and its
bindings, endpoints and scope storage. It is noexcept move
constructible, neither copyable nor assignable nor default constructible.

| Public operation | Inputs and outcome |
| --- | --- |
| Create | Const CompositionDefinition reference wrapper, span<const SSequenceStep>; static TResult<SequencePlan>. Checks shape, every node once, bindings and dependency order. |
| HasValue, Interface | noexcept bool and optional ContractView. |
| Steps | noexcept span<const SSequenceStep> on const lvalues, empty if invalid; const rvalue deleted. |
| CheckAssociations | noexcept TResult<void>, checks current shape and steps without callbacks. |
| CheckScopes | SequenceAuthorityScopes; noexcept TResult<void>, requires one scope per node and empty native-node scopes. |
| Execute | ArgumentSequenceView inputs, explicit SSequencePolicy, optional SSequenceControl; SequenceResult. |
| ExecuteScoped | Same inputs/policy with explicit SequenceAuthorityScopes before optional control; SequenceResult. |

Explicit scoped execution does not consult captured grants. Create
and execution may allocate; exceptions follow trusted invocation
boundaries. SequenceResult aliases expected<SequenceOutputs,
SSequenceFailure>. The output owner is noexcept move constructible,
neither copyable nor assignable nor publicly default constructible.
Arguments returns a const-lvalue noexcept ArgumentSequenceView; Find
takes string_view and returns const SNamedArgument* or null. Both
const-rvalue overloads are deleted. Owners release in reverse
execution order. Output views may not directly alias composite input
values; embedded references retain original lifetime rules.

Failure preserves phase, error, completed successful node invocations
and selected node (NoNode outside a node), including nested invocation
failure when applicable. It publishes no partial output. Stop and
deadline observations do not force interruption or undo native effects.
Keep borrowed definitions and callback code live and synchronized.

## Values and lifetime

External inputs are read-only named borrowed values for the synchronous
call. The sequence maps validated port indices to canonical named
arguments and omits absent optional values. No coercion, hidden clone,
default or automatic transfer is permitted.

Node owners are retained in a per-node array for the entire call and
successful result lifetime. Composite outputs are read-only named views
into these owned payloads. One payload may serve multiple read-only
consumers. The initial result deliberately retains all intermediate
owners, not only externally visible ones; last-use optimization is
deferred. The result is move-only, with lvalue-only argument views.
Borrowed names and representations, native state and any references
inside payloads retain their original lifetime constraints. Moving or
destroying borrowed definitions, bindings or endpoint/scope storage
during use violates the trusted native contract.

Direct input-to-output links are valid structure but unsupported in
this borrowed-input / owned-result execution profile. Use an explicit
operation to produce an owned value. No claim is made that an arbitrary
borrowed payload becomes owned or cloneable.

## Boundaries and failure

Caller-supplied structural budgets from Task 071 bound node, port,
connection and identifier counts. Plan creation checks step count before
allocation; execution preallocates owner slots, output views and reusable
node argument scratch before callbacks. Actual invocation output
construction may allocate. Routing scans the bounded connection list
for each step; no extra per-edge owner copy or dynamic scheduler.

The first returned failure stops the sequence. A structured failure
reports phase, error, completed node count, failed node index when
applicable, and the original invocation failure when present. Completed
nodes may already have produced effects; a failure is not rollback,
retry, compensation or a claim about their external outcome. No partial
result is published. Exceptions propagate at the existing trusted
invocation boundary; native owners are cleaned up but prior effects
are not reversed.

Optional standard stop tokens and monotonic deadlines are observed
before outer callbacks, between nodes, before final output validation
and before publication. Cancellation takes precedence when both are
observed. Neither interrupts an already entered synchronous callback
or proves effect rollback. For conditional branches and bounded repetition, see
[structured control](structured-control.md). For a graph that invokes
other composed endpoints, see [recursive composition](recursive-composition.md).

## Qualification

The independent SDK/native consumer exercises actual 20 -> increment ->
double -> 42 execution, exact selected endpoints, order and dependency
refusal, missing admission, optional presence, fan-out, noncloneable
immovable ownership, first and later failures, cancellation/deadlines
and output construction failure. Protected invocation regression
coverage additionally composes a no-output node with a protected effect
and exercises missing/revoked authority and prior completed progress.
Paired direct checked invocation and composed execution workloads use
the same arithmetic, external contract checks, node bindings and
result oracle. Plan/fixture construction is outside the measurement.
Timing and C++ allocations are separated, with seven timing samples,
warmup, positive instrumentation control and balanced allocation checks.
No arbitrary timing threshold or cross-platform guarantee.
