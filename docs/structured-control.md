# Structured control

Task 073 adds optional native `ControlPlan` factories above
[validated sequences](sequence-composition.md). Conditional and repetition
share one immutable plan representation; no arbitrary graph cycles,
nesting, general-purpose interpreter, scheduler or implicit authority.

```mermaid
flowchart TD
    I["Validate outer contract and all child plans"] --> P["Admit and evaluate pure bool predicate"]
    P -->|true| T["Execute selected true branch"]
    P -->|false| F["Execute selected false branch"]
    T --> O["Validate owned result"]
    F --> O
```

All alternatives are checked structurally before callbacks. The predicate
has exactly one required output with the caller-selected exact native bool
representation, complete empty effect/authority coverage, and normal native
endpoints with effect-free requested and offered declarations. This is a
trusted contract, not sandboxed proof that arbitrary code has no effects.
Only the chosen branch is admitted and invoked; failure never selects a fallback.

```mermaid
flowchart TD
    S["Borrow initial named state"] --> P{"Predicate"}
    P -->|true| B{"Iteration budget available?"}
    B -->|yes| N["Execute body; retain owner of next state"]
    N --> P
    B -->|no| E["Explicit limit failure"]
    P -->|false| F["Execute finalizer"]
    F --> R["Validate and publish owned result"]
```

The pre-test repetition profile requires identical named, required state
ports and exact representation associations across outer input, predicate,
body input/output and finalizer input. The finalizer produces the outer
output signature. Names match without positional interpretation or
conversion; zero iterations still execute the finalizer. Conditional
inputs and outputs match exact names, representations and presence.
All possible children require complete declared coverage; the outer
contract conservatively covers their effect and authority requirements.
Every child sequence retains its own admission, mandatory assessments,
conditions and protected effect-time authority checks.

`SControlLimits` sets finite iteration and total planned node-invocation
bounds. Worst-case budget includes the last predicate, every permitted
body and finalizer, with checked multiplication and addition. Conditional
budget covers the predicate and larger alternative. Insufficient budget
is rejected before callbacks; true after the last permitted iteration
returns Limit / value_too_large, never silent success. Owner capacity
is reserved before callbacks, child invocations may still allocate.
All successful body owners remain live until result destruction and
are released in reverse order across iterations. The result is move-only.
Initial state and native references embedded in payloads retain borrowed
lifetime rules. No hidden clone; predicate results are destroyed after
boolean observation. Memory is bounded in retained owner count, not
arbitrary payload byte size or synchronous callback duration.

Outer admission, mandatory property assessment and before/after validation
remain distinct. The same stop token and absolute monotonic deadline are
passed to every child and observed at control boundaries. First failure
ends execution with phase, completed body iterations, completed node
invocations, selected branch if known and original child failure when
applicable. These are local progress facts, not proof of external effects.
Exceptions follow the existing trusted invocation boundary. No partial
result, forced interruption, implicit retry, compensation or rollback.

## Installed structured control declarations

Include ue/composition/ControlPlan.hpp.

| Declaration | Public fields or call shape |
| --- | --- |
| SControlChild | Const SequencePlan reference wrapper Plan and SSequencePolicy Policy. |
| ControlAdmissionOperation | Function pointer TResult<void>(ContractView, ArgumentSequenceView). |
| SControlPolicy | Admit and AssessProperty default null; SArgumentValidationPolicy Arguments default empty. |
| SControlScopes | SequenceAuthorityScopes Predicate, First, Second. |
| SControlLimits | size_t MaxIterations and MaxInvocations. |
| EControlPhase | Preflight, Admission, MandatoryProperties, BeforeExecution, Boundary, Predicate, Branch, Limit, Body, Finalizer, AfterExecution. |
| SControlFailure | Phase, error_code Error, size_t CompletedIterations and CompletedInvocations, optional<bool> Branch, optional<SSequenceFailure> Child. |

ControlPlan is noexcept copy/move constructible, neither assignable
nor default constructible. Factories and structural operations
are noexcept; execution is not.

| Public operation | Inputs and outcome |
| --- | --- |
| CreateConditional | ContractView interface, SControlChild predicate/whenTrue/whenFalse, const NativeRepresentation reference wrapper boolean, size_t maxInvocations; static TResult<ControlPlan>. |
| CreateRepetition | Same interface/predicate, body and finalizer children, exact boolean association and SControlLimits; static TResult<ControlPlan>. |
| CheckAssociations | TResult<void>; checks all children, admission callback presence, exact ports, bool predicate profile, coverage and budget. |
| Interface | ContractView copy. |
| ChargeExpansion | size_t& activations, size_t& invocations; TResult<void>. Charges conservative child/block and leaf budgets, including both conditional branches or bounded repeated children. Failure can leave earlier budget deductions applied. |
| CheckScopes | SControlScopes; TResult<void>, checks all three scope shapes, even unselected children. |
| Execute | ArgumentSequenceView, SControlPolicy, optional SSequenceControl; ControlResult. |
| ExecuteScoped | Same inputs/policy with SControlScopes before optional control; ControlResult. |

Missing child admission is permission_denied; unsupported shape or
coverage is operation_not_supported; budget exhaustion value_too_large.
Structural errors propagate. ControlResult aliases expected<ControlOutputs,
SControlFailure>. The output owner is noexcept move constructible,
neither copyable nor assignable nor publicly default constructible.
Arguments returns noexcept ArgumentSequenceView on const lvalues
(const rvalue deleted); CompletedIterations and CompletedInvocations
return noexcept size_t, SelectedBranch returns noexcept optional<bool>.
Retained body and final result owners release in reverse order.
Callbacks and borrowed definitions remain trusted and live; the
result neither proves effect rollback nor owns referenced external
state.

## Qualification

The independent native and installed SDK consumer exercises both branches,
predicate refusal, exact boolean associations, zero/one/multiple iterations,
budget overflow, bounded nontermination, state-name compatibility, immovable
payload retention, failure cleanup, deadlines and cancellation. Protected
child controls exercise selected-branch authority, missing/revoked grants,
unselected-branch isolation and conservative outer effect coverage. Paired specialized checked
repetition and prepared control execution use the same child sequences,
three body iterations, result oracle and outer validation. Separate timing
and allocation programs exclude plan preparation, verify balanced native
allocations with a positive instrumentation control, and report seven
timing samples after warmup. No arbitrary timing threshold.
