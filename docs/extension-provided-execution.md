# Extension-provided execution

Task 077 introduces an optional trusted-native deferred execution profile
using an explicitly selected versioned executor point. The provider and
target are separate contributions. Existing native invocation, worker,
completion and isolated execution interfaces remain independent.

```mermaid
flowchart TD
    A["Exact executor point and target binding"] --> B["Independent host admission"]
    B --> C["Typed executor invocation"]
    C --> D["One-shot submission creates host-owned pending worker"]
    D --> E["Provider output validation and renewed admission"]
    E --> F["Release worker / independent target invocation"]
    F --> G["Completion observation"]
    G --> H["Native join / actual termination"]
    H --> I["Owned validated result or structured failure"]
```

The versioned contract ue.executor.deferred 1.0.0 has a required
submission input of native type DeferredSubmission and no outputs.
A separately compiled trusted static executor calls Launch once.
The submission is borrowed only during the provider invocation on the
calling thread. It must not be retained, called by a validator or
transferred across threads. The invocation pipeline enables Launch only
inside provider behavior; admission, mandatory property and validation
callbacks cannot substitute for a provider submission. It exposes
neither target code nor authority.
The host owns the pending worker, completion and release gate. Duplicate
or absent submission, refusal or exception cannot release target work.
No provider claim of success or termination is accepted.

The host checks the exact point and provider/target associations, explicit
current trust and applicable leases. It holds the point scope gate until
the worker joins. The host must keep definitions, inputs, callback state
and applicable leases live and stable, including through destruction of
returned values. The synchronous adapter borrows input payloads; the
caller must not mutate them while execution is in progress. Target
invocation runs independently on the worker with its own admission,
mandatory property assessment, argument and condition validation.
The initial profile refuses protected contracts, nonempty authority
scope, untrusted targets and requested hard isolation. Trusted native
callbacks are not sandboxed. The explicit limits count workers and
input arguments, not arbitrary native allocation, CPU or wall time.

```mermaid
stateDiagram-v2
    [*] --> Requested
    Requested --> Rejected: refusal / submission failure
    Requested --> Accepted: validated provider submission
    Accepted --> Pending
    Pending --> Running: worker released
    Pending --> Terminated: release refused and joined
    Running --> Terminated: joined
```

Cancellation uses the caller's single explicit stop token and one
optional absolute monotonic deadline. The provider may inspect the
control, and a cooperative target can receive the same control through
its stable state. Existing native invocation has no implicit execution
context injection. Boundaries check stop and deadline before release,
before target invocation and after join. Expired observation does not
prove termination or force interruption; the synchronous caller still
joins. A noncooperative native callback can block indefinitely.
No implicit retry, detach, compensation or rollback.

Result ownership follows InvocationOutputs; borrowed names,
representations and embedded references retain their original lifetime
requirements. Failures distinguish selection, admission, submission,
launch, release, observation, join, target and exception; retain the
original invocation failure or exception when available. Worker launch,
actual work entry, possible target behavior, completion readiness,
successful completion delivery, deadline observation and stop request
are separate facts.

The paired benchmark measures a fixed checked native worker and the
extension-selected deferred worker, with the same target, completion and
join. The direct reference omits provider contract invocation and the
pending release gate; it is a baseline rather than an identical internal
algorithm. Setup excluded. Separate allocation and timing programs.
Allocation tracking measures only the calling thread, not worker-local
allocations or OS thread resources; cross-thread balance is not inferred.
See [Custom Extension Points](custom-extension-points.md),
[Concurrent Execution](concurrent-execution.md),
[Execution Lifecycle](execution-lifecycle.md) and
[Cancellation and Temporal Semantics](cancellation-temporal-semantics.md).

## Installed public declaration reference

DeferredSubmission is a one-shot borrowed capability valid only within the
synchronous trusted provider call. It may not be retained, transferred across
threads or invoked by validators. Host policy independently admits the provider
and selected target at applicable stages. The current supported profile is
explicitly trusted pure native, not isolation. Execute owns worker and
completion observation, joins before returning and preserves facts for launch,
entry, delivery, expiry and stop. A timeout does not prove target termination
or rollback.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### ExtensionExecution.hpp

Include `ue/extension/ExtensionExecution.hpp`; namespace `ue::extension`.

- `inline constexpr std::string_view DeferredContractIdentity = "ue.executor.deferred";`
- `inline constexpr SVersion DeferredContractVersion{1, 0, 0};`

**struct SDeferredControl**

- `std::stop_token Stop;`
- `execution::OptionalDeadline Deadline;`

**class DeferredSubmission final**

- `DeferredSubmission(const DeferredSubmission&) = delete;`
- `DeferredSubmission& operator=(const DeferredSubmission&) = delete;`
- `[[nodiscard]] TResult<void> Launch() const noexcept;`
- `[[nodiscard]] const SDeferredControl& Control() const noexcept;`

**Namespace declarations (continued)**

- `enum class EDeferredAdmissionStage { Submit, Release };`
- `enum class EDeferredTarget { Unsupported, TrustedPureNative };`
- `using DeferredProviderAuthorization = bool (*)(EDeferredAdmissionStage, contributions::ContributionView, const contributions::ContributionBinding&, void*) noexcept;`
- `using DeferredTargetAuthorization = bool (*)(const contributions::ContributionBinding&, const invocation::InvocationEndpoint&, void*) noexcept;`

**struct SDeferredPolicies**

- `PointAdmissionOperation Point = nullptr;`
- `invocation::SInvocationPolicy ProviderInvocation;`
- `invocation::SInvocationPolicy TargetInvocation;`
- `DeferredProviderAuthorization Provider = nullptr;`
- `DeferredTargetAuthorization Target = nullptr;`
- `void* Context = nullptr;`
- `EDeferredTarget Profile = EDeferredTarget::Unsupported;`

**struct SDeferredLimits**

- `std::size_t MaxWorkers;`
- `std::size_t MaxArguments;`
- `bool RequireIsolation = false;`

**Namespace declarations (continued)**

- `enum class EDeferredPhase { Selection, Admission, Submission, Launch, Release, Observation, Join, Target, Exception };`

**struct SDeferredFacts**

- `execution::EExecutionState State = execution::EExecutionState::Requested;`
- `bool WorkerLaunched = false;`
- `bool WorkerEntered = false;`
- `bool TargetMayHaveRun = false;`
- `bool CompletionReady = false;`
- `bool CompletionDelivered = false;`
- `bool ObservationExpired = false;`
- `bool StopRequested = false;`

**struct SDeferredFailure**

- `EDeferredPhase Phase;`
- `std::error_code Error;`
- `SDeferredFacts Facts;`
- `std::optional<invocation::SInvocationFailure> Invocation;`
- `std::exception_ptr Exception;`

**struct SDeferredSuccess**

- `invocation::InvocationOutputs Outputs;`
- `SDeferredFacts Facts;`

**Namespace declarations (continued)**

- `using DeferredResult = std::expected<SDeferredSuccess, SDeferredFailure>;`

**class ExtensionExecution final**

- `[[nodiscard]] static DeferredResult Execute(PointCatalog& catalog, const PointHandle& point, const PointBinding& selected, const invocation::InvocationEndpoint& provider, const contributions::ContributionBinding& target, const invocation::InvocationEndpoint& endpoint, contract::ArgumentSequenceView inputs, SDeferredPolicies policies, SDeferredLimits limits, SDeferredControl control = {}, authority::AuthorityScopeView scope = {});`
