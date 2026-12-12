# Capability registry and provider activation

**DD005 · Task 012 integrated through PR #8**

A trusted host fixes the contracts, implementations, authority and limits before
[startup](runtime.md#lifecycle-and-ownership). Only lifecycle, availability and diagnostic
state change. Core and Runtime have no registry dependency. This is a synchronous C++23
boundary with no daemon, hot plug, plugin ABI, transport, configuration parser, identity
service, production grants, persistent audit or public runtime controls.

## Host example

Link `Universal::SystemRegistry` and, on a supported AUTO build, `Universal::SystemNative`.
The host provides an authority and passes a context it established. An empty authority denies
access. The example uses exact selection. It returns the read failure first if both the read
and cleanup fail. Inspect trusted diagnostics before releasing the runtime when needed.

**Compilable example** · See the [host guide](../guides/host.md) for build context and tests.

```cpp
#include <universal/native_system_provider.hpp>
#include <universal/system_registry.hpp>

namespace example {
using namespace universal;

Result<CpuInfo> sample(Authority authority, const Caller& caller) {
    RegistryOptions config{system_contracts(), {}, std::move(authority)};
    config.providers.push_back(system_provider(make_native_system_provider));
    auto registry = make_registry(std::move(config));
    if (!registry) return std::unexpected{std::move(registry).error()};

    auto& access = **registry;
    std::vector<RuntimeComponentEntry> entries;
    entries.push_back({std::move(*registry)});
    auto runtime = make_runtime({}, std::move(entries));
    if (!runtime) return std::unexpected{std::move(runtime).error()};
    auto started = (*runtime)->start();
    if (!started) return std::unexpected{std::move(started).error()};
    if (*started == StartOutcome::stopped)
        return std::unexpected{Error{ErrorCode::cancelled}};

    auto cpu = access.invoke<SystemCpuRead>(caller, {"system.native", "default"});
    (void)(*runtime)->request_stop();
    auto stopped = (*runtime)->finish_stop();
    if (cpu && !stopped) return std::unexpected{std::move(stopped).error()};
    return cpu;
}

Result<SystemInfo> sample_unique(Registry& access, const Caller& caller) {
    return access.invoke<SystemInfoRead>(caller);
}
} // namespace example
```

With native OFF, omit the native include and registration. Keep the six contracts if useful,
or inject an independent DD002 factory under its own key. An explicit empty factory is invalid.
Generic hosts link only `Universal::Registry` and include `<universal/registry.hpp>`.

The unique component stays at its original address across ownership transfers. A borrow becomes
invalid if Runtime construction fails or its owner is destroyed. Finish transfers before sharing,
invoke lifecycle hooks only through Runtime, and end concurrent access before destruction.
Keep request views, input, contexts and captured dependencies alive and stable for their use.
Join requesting threads even after stop completes. Results own their data. No provider escapes.

## Contracts and composition

- Capability and provider IDs are exact lowercase ASCII, 1–16 dot-separated segments and at
  most 255 bytes. Each segment matches `[a-z][a-z0-9]*(_[a-z0-9]+)*` in full and occupies
  1–63 bytes. Instance IDs are one such segment. No normalization, embedded NUL or patterns.
  Reserve `system` and `runtime` for engine definitions. The trusted host controls registration.
  External publisher ownership remains open.
- A contract type defines stable `id`, `version` (three unsigned 32-bit components), `Input`,
  `Output`, `requirements()` and `project`. Use `NoInput` for no argument and inherit
  `PublicOutput<T>` only for safe owned payloads. Otherwise project successes explicitly,
  filtering embedded diagnostics. `RegistryContract` requires `project` to return exactly
  `Output` by value. Return errors from the provider method so they pass through the error
  filter. The final move of `Result<Output>` out of the dispatch frame must be nonthrowing.
  The compiler rejects incompatible contracts before execution. This transfer happens after
  dispatch and cannot trigger another invocation or quarantine the provider.
- Declare read or write, unique nonempty effects and permission names, and any direct member
  references. Each declared set must cover the corresponding requirements of every member.
  References require exact versions and unique leaves, excluding cycles and nesting. Reads
  cannot compose writes.
- Supply `Contract::define<C>()` once. Bind a trusted member with `Binding::bind<C, P, &P::read>()`
  and register the factory and bindings with `Provider::define<P>`. The method returns
  `Result<C::Output>` and takes no argument for `NoInput`, the input, or the input and a
  stop token. Call `invoke<C>(caller, selector, input)`. The registry checks exact C++ contract
  and storage types and versions before private dispatch into a typed stack frame. Type names,
  strings and hashes alone never prove compatibility. Hosts must review method semantics and
  payload ownership. See [the second domain used in tests](../../tests/registry/check.hpp).
- `make_registry` accepts empty and contract-only configurations. It rejects duplicate contracts,
  duplicate provider/instance pairs, missing implementations, empty or duplicate bindings,
  incompatible types or versions, and missing member bindings on the same instance. Failure
  publishes nothing and runs no policy, factory or read. Host configuration assembly can itself
  allocate and throw before entering the fallible factory. Bound metadata and handle those
  failures at the host boundary.

[All six System Provider contracts](system-provider.md#operations-and-fields) use version
0.1.0, `NoInput`, and the DD002 outputs in table order. Each read declares its ID as effect
and required permission. `system.info.read` also declares the five leaf IDs in OS, CPU, memory,
uptime and hostname order. It invokes the existing nonvirtual `read_info()` once on one instance.
Only a fully authorized aggregate can return partial results. The projection preserves sampling
times, validated successes, section order and OS-first all-failed precedence. No extra privileges
are requested. Even read-only results can reveal machine identity, activity and resources.

## Visibility and authorization

Host policy must be thread-safe, bounded and deny unknown contexts. Bind the address of a live
host-owned `Caller` to an authenticated principal and remove that association before reuse.
Only explicit `Decision::allow` grants access. Missing, uncertain and throwing authorities fail
closed. Keep diagnostics and lifecycle APIs inside the trusted host. Process-local C++ code
already shares the host's privileges.

| Check | Entitlement |
| --- | --- |
| `discover` | List visible bindings. Apply `inspect` to each exact target and every referenced member. Hide the whole aggregate if a member is hidden. |
| `resolve_scope` | Complete visibility for a capability alone or with a provider. Decide independently of membership, even for empty scopes. Without it both shortcuts give `permission_denied`. |
| `inspect` | With no descriptor, allow disclosure of exact existence or absence. With a descriptor, allow metadata and availability. Deny protected targets at the existence check. |
| `startup` | Authorize one eager factory for the exact key, with no caller and zero reads. |
| `activate` and `invoke` | Evaluate the canonical descriptor, including all effects and permissions, and each member separately. A lazy factory requires both grants. Recheck before reading. |
| `disclose_codes` | Permit known portable provider error codes for this operation and its members. Otherwise substitute `unavailable`. Always remove native details, text and operation names. |

Resolve over all declared bindings, including disabled, failed and unavailable ones. Zero matches
give `not_found`, multiple give `ambiguous`. Never reroute. Use `{"system.native"}` for
provider-only selection. Use the exact pair for restricted callers. Validate syntax before
resolution. Check visibility before target-dependent saturation. Observations never grant
access. Lists capture rows separately and expose only filtered counts. A targeted description
captures one binding. No atomic revocation guarantee spans policy calls and external effects.

Malformed input, incompatible composition and unrepresentable limits give `invalid_argument`.
Denial gives `permission_denied`. When lazy activation fails, the initiator and callers queued
for that instance before the factory publishes its outcome share the same factory failure.
Each caller must still pass visibility and invocation checks for its own exact binding and
all aggregate members. Only callers with code disclosure for those requirements receive the
portable cause. Others receive `unavailable`. No caller receives the factory's private details.
Later calls, disabled instances and queued calls after quarantine receive `unavailable`.
Allocation failure, excess composition and saturation give `resource_exhausted`, subject to
provider code filtering. Lifecycle rejection gives `invalid_state`. Admitted waiters interrupted
by stop receive `cancelled`. See [portable errors](core-contracts.md#portable-c-contract).

## Activation and ownership

```mermaid
stateDiagram-v2
    accTitle: DD005 provider lifecycle
    accDescr: Disabled instances never activate. Inactive instances can fail or activate once. Active or quarantined acquisitions are released at shutdown.
    [*] --> disabled
    [*] --> inactive
    inactive --> failed: Eager startup denied
    inactive --> activating: Factory committed
    activating --> failed: Factory failed
    activating --> active: Published
    active --> failed: Invocation exception
    active --> stopping: Drain complete
    failed --> stopping: Quarantined acquisition only
    stopping --> stopped: Cleanup attempted
```

Lazy and optional are the defaults. Discovery never activates. Only eager providers may be
essential. Runtime rejects an optional entry containing any essential provider before hooks.
Optional eager denial or failure leaves the instance failed. Essential failure starts rollback.
An individual lazy denial leaves the shared instance intact. A failed factory owns partial
cleanup and gets no retry during this lifecycle. Null success is `internal_error`. Successful
factories transfer exclusive ownership to preallocated slots. Only published acquisitions
receive cleanup. Failed and disabled definitions without acquisitions retain their states.

Availability starts unknown or disabled. Publication makes bindings available. A returned
`unsupported` or `unavailable` marks only that binding unavailable until a successful call.
This observation never blocks another authorized read. Failed, stopping or stopped instances
report unavailable. Recoverable allocation exceptions leave an active instance usable. Other
unexpected invocation exceptions give `internal_error` and quarantine before releasing the
execution slot. Trusted code must guarantee safe destruction and quiescence even on failure
and terminate if integrity is uncertain. Exception text is discarded.

## Admission and shutdown

```mermaid
sequenceDiagram
    accTitle: Attempt, admission, effect commits and completion
    accDescr: A visible attempt reserves capacity. Runtime orders each factory and read commit against stop. Stop cancels waiters and drains committed calls before release.
    participant C as Host caller
    participant G as Registry
    participant R as Runtime
    participant P as Provider
    C->>G: Attempt typed invocation
    G->>R: Check running
    G->>G: Resolve visibility and reserve capacity
    G->>G: Authorize and wait for exclusive use
    opt Inactive instance
        G->>G: Recheck visibility, effects and activation
        G->>R: Commit factory if running
        R-->>G: Accepted
        G->>P: Construct
        P-->>G: Publish successful acquisition
    end
    G->>G: Reauthorize before read
    alt Stop wins
        R-->>G: Close admission and signal cancellation
        G-->>C: Cancel without reading
    else Read commit wins
        G->>R: Commit read while running
        G->>P: Invoke with exclusive use
        R-->>G: Stop may now close admission
        P-->>G: Complete or cooperate with cancellation
        G-->>C: Filtered outcome
    end
```

A visit tracks consumer work through preflight. A visible typed attempt reserves global and
instance capacity together before operation authorization and queueing. It holds both until
dispatch exits. Each instance admits one exclusive executor. Waiting releases the state mutex.
After waiting, check visibility and the grants needed for the next action. Recheck again after
activation. No caller borrows another's grants. Independent instances can overlap.

The final `commit_action` check under the Runtime state mutex orders each effect against
stop acceptance. Once it succeeds the action may run even if stop arrives before the call
enters provider code. Startup uses the starting state for eager factories. Workload commits
require running and a successful component start. The only nested order is registry then
Runtime. Runtime releases its lock before hooks and token dispatch. Registry releases its
lock before policy, factory, invocation, cleanup and provider destruction. Never reenter
dispatch, drive lifecycle or wait for dependent work from those hooks.

A waiter observes its instance generation before unlocking. Release and a scoped stop callback
advance and notify it. Late registration also wakes the waiter. The callback takes no state lock,
performs no cleanup and cannot throw. Deregister outside locks before leaving the wait. No
permanent workers, fairness or latency guarantees. Stop wakes waiters independently of
`finish_stop()`. Committed calls can cooperate via their token. Reserve `cancelled` for
confirmed cancellation. Noninterruptible DD002 reads drain normally.

Use [DD004's single deadline](runtime.md#shutdown-budget) for drain and reverse publication
cleanup, including a failed essential start's own unwind. Preserve the first failure, check
expiry after draining and between releases, and continue after errors or timeout. Call a
provider's optional `Result<void> close(const ShutdownContext&)` once and always destroy by
nonthrowing RAII. Preserve external resources unless the contract explicitly specifies otherwise.
Shutdown and destructor fallback can block indefinitely. Never destroy live work forcibly.

## Limits and diagnostics

| Immutable host limit | Default |
| --- | ---: |
| Contracts | 4096 |
| Distinct provider IDs | 256 |
| Instances | 1024 |
| Bindings | 16384 |
| Admitted invocations including waiters | 256 |
| Admitted per instance including waiters | 64 |

Zero permits none. Validate representability and check remaining capacity before adding.
Sorted indexes hold contract positions and binding triples, sized by actual composition.
Binary search supports all three selectors without a hash table or temporary owned key.
Construction checks provider keys by scanning earlier providers. Large overrides increase
validation cost. Bound metadata, preflight, discovery and host threads separately. Metadata,
startup, shutdown and diagnostics do not consume invocation slots.

Trusted `diagnostics()` copies counts, policies, states, binding availability and failure
details under the state mutex. `ProviderDiagnostics::first_failure` retains the first
activation or invocation error. When an unexpected invocation exception causes quarantine,
`quarantined` becomes true and `quarantine_code` records `internal_error` without allocation.
This code survives shutdown alongside any earlier error and independent `cleanup_failure`.
Running includes reserved authorization and execution outside the serialization wait.
Drop diagnostic text if the operation exceeds 255 bytes or the message exceeds 1024 bytes.
Retry a failed snapshot after allocation recovery.
No rolling history, automatic retries or continuous timing.

## Verification

The `registry_*` CTests cover composition, lifecycle, disclosure, allocation faults, concurrent
activation, quotas, cancellation and controlled System Provider results. AUTO also exercises
real native activation. These tests use injected policy and establish no production identity,
side-channel resistance, cross-process isolation or release qualification.

Run `universal_registry_allocation_tests --measure` separately. It reports sizes, mean
steady-clock nanoseconds and ordinary scalar allocation counts with a positive control.
Construction excludes input assembly and destruction. Synthetic bindings share a test type.
A missing lookup measures resolution without a payload. Successful description includes policy
and owned copies. Direct and registered calls use the same
controlled object before and after ownership transfer, with the first lazy call separate.
The checksum consumes results. Counts exclude direct allocator APIs and over-aligned allocation.
Build mode, instrumentation, scheduling and host load affect samples. No timing gate applies.
