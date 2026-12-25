# Recursive composition

The optional trusted-native recursive execution profile uses explicit
versioned contribution metadata and existing exact typed graph definitions.
A composed endpoint associates a sequence, control block, or ordered
graph of composed endpoints. The caller owns stable definitions,
step arrays, bindings, policies and borrowed initial values. Registration
does not establish admission or authority.

```mermaid
flowchart TD
    A["Published composed endpoint"] --> B["Explicit ordered graph"]
    B --> C["Reusable composed endpoint"]
    C --> D["Scoped sequence or control block"]
    D --> E["Existing native or protected invocation"]
```

The optional structural validation entry point checks the same
associations as execution without invoking callbacks. A host can
validate a composition before registering its metadata. Every composed
call is admitted independently using its exact selected binding and
endpoint.

All structural associations and explicit call-site scope shapes are
checked before callbacks. The initial profile requires the exact same
contract facets for an endpoint and its binding; it does not adapt
compatible but distinct facets. All reachable graph occurrences are
checked, including both alternatives within control blocks. The caller
sets aggregate depth, activation and invocation limits. The native
implementation additionally caps depth at 64; control bounds charge
both conditional branches conservatively. A repeated control body
uses its explicit call-site scopes. No captured grants are used on
this path. Current authority remains enforced by protected invocation.

The result retains move-only sequence/control owners in execution
order and releases them in reverse order. Output views borrow those
owners. Native payload references to initial inputs or external
objects retain their original lifetime constraints. Returned errors
include the nested graph node path, known completed leaf invocations
and the original sequence or control failure. No partial result is
published, and failure does not imply effect rollback.

The synchronous native profile is not a sandbox, scheduler, language
runtime or general self-recursion mechanism. Callers must externally
synchronize access and keep all definitions and scope owners live.
The same absolute deadline and stop token apply at every boundary.

See [SDK integration](sdk-integration.md) and
[structured control](structured-control.md).

## Installed recursive execution declarations

Include ue/composition/RecursiveExecution.hpp.

| Declaration | Public fields or call shape |
| --- | --- |
| ComposedAdmissionOperation | Function pointer TResult<void>(const ContributionBinding&, const SComposedEndpoint&, ArgumentSequenceView, SArgumentValidationPolicy). |
| SComposedPolicy | Admit and AssessProperty default null, SArgumentValidationPolicy Arguments default empty. |
| SComposedStep | size_t Node, const ContributionBinding and SComposedEndpoint reference wrappers Binding and Endpoint, SComposedPolicy Policy. |
| SComposedGraph | Const CompositionDefinition reference wrapper Definition, span<const SComposedStep> Steps. |
| SComposedSequence | Const SequencePlan reference wrapper Plan, SSequencePolicy Policy. |
| SComposedControl | Const ControlPlan reference wrapper Plan, SControlPolicy Policy. |
| SComposedEndpoint | ContributionView Contribution, variant<SComposedSequence, SComposedControl, SComposedGraph> Body. |
| ComposedScope | variant<SequenceAuthorityScopes, SControlScopes>. |
| SRecursiveLimits | size_t MaxDepth, MaxActivations, MaxInvocations. |
| ERecursivePhase | Preflight, Boundary, Admission, MandatoryProperties, BeforeExecution, Child, AfterExecution. |
| SRecursiveFailure | Phase, error_code Error, vector<size_t> Path, size_t CompletedInvocations, variant<monostate, SSequenceFailure, SControlFailure> Child. |

RecursiveExecution has static constexpr size_t MaxNativeDepth = 64.
Validate accepts const ContributionBinding& and SComposedEndpoint&,
SComposedPolicy, span<const ComposedScope> and SRecursiveLimits,
returning expected<void, SRecursiveFailure>. The endpoint reference
is const. Structural validation performs no admission or behavior
callbacks. Execute takes the same binding and endpoint, inserts
ArgumentSequenceView inputs before policy, and accepts an optional
SSequenceControl after limits; returns RecursiveResult. Both functions
may allocate and are not noexcept.

RecursiveResult aliases expected<RecursiveOutputs, SRecursiveFailure>.
The owner is noexcept move constructible, neither copyable nor
assignable nor publicly default constructible. Arguments returns
noexcept ArgumentSequenceView on const lvalues (const rvalue deleted);
CompletedInvocations returns noexcept size_t. Successful results retain
sequence/control owners in execution order and release them in reverse.
Scopes are consumed in depth-first occurrence order, with independent
entries for reused endpoints; exact scope shapes and aggregate
limits are checked before callbacks. Failure preserves the known
path and completed invocation count and nested child error, not a
partial output or rollback guarantee. No hidden scheduling, authority
propagation, general self-recursion or independent ownership of
borrowed associations.
