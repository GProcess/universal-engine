# Task 109 — Operational preflight

The [M11 plan](m11-task-plan.md) was [integrated](https://github.com/GProcess/universal-engine/pull/151#issuecomment-8219495020)
at `c3b16569faca03f80402c8c330bbb98636af4adf`,
tree `5ad8d45dfa7ef4ee814fa27e2621d272a8dc8014`. The [published baseline](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8219008778)
is 1.2.0. This review supplies inputs to M11-E01 and E09.
No service was installed, listener opened or checkpoint deployed. Candidate
designs below require their applicable decisions before implementation.

## Ownership and reuse

| Existing boundary | Evidence and consequence for a resident host |
| --- | --- |
| [Build](../../cmake/HostTargets.cmake) and [entry point](../../app/host/Main.cpp) | Optional Windows/Linux host, private support library and verified JSON header. The passive executable supplies an empty enabled set. Keep old commands, profiles and disabled builds independent. Never turn extraction or configuration into activation. |
| [Command processing](../../app/host/Commands.cpp) and [limits](../../app/host/Configuration.hpp) | Commands process explicit arguments and return. The 16 KiB configuration document and default 64 contributions (maximum 1024) bound different inputs. Neither limits the number of pending requests, workers or lifetime diagnostics. |
| [Environment](../../app/host/Environment.hpp) and [implementation](../../app/host/Environment.cpp) | Synchronous, externally synchronized, nonmovable. Start requires Created. Stop requires Running and retires authority before dropping the catalog. A stopped object cannot restart. An invocation or discovery must unwind first. Preserve the [per-request owner](092-host-assembly.md) within the longer process lifetime. |
| [Composition](../../app/host/CompositionSession.hpp) and [host tests](../../tests/HostTests.cpp) | A native lease or a discovery visitor protects each leaf. External sessions can be borrowed. Grants are per call site. Do not retain borrowed selections, session pointers or grants in a pending request, checkpoint or diagnostic. Existing tests cover reentrant stop refusal, revocation and terminal stop. |
| [Execution records](../../docs/execution-lifecycle.md), [cancellation](../../docs/cancellation-temporal-semantics.md) and [flow control](../../docs/flow-control.md) | ExecutionLifecycle records one execution. The owner must close admission, wake waiters, account for accepted work and prove completion. Waiting channels can bound storage but introduce synchronization and require quiescence. Expiry ends a wait without proving termination. |
| [Local peers](../../docs/local-multi-instance.md) and [sessions](../../include/ue/instance/LocalSession.hpp) | Trusted same-user profile with a one-shot listener, fresh incarnation, peer checks and explicit pairwise secret. Public descriptors cannot authorize control. Scalar invocation alone does not define status, drain or stop. Recreate consumed listeners under a cap. A distinct service account needs a separately reviewed path. |
| [Remote component](../../cmake/CoreTargets.cmake) and [session](../../include/ue/instance/RemoteSession.hpp) | Keep OpenSSL optional. Existing mutual TLS, trust anchor, exact pin, roles and contract checks precede local effect authorization. Preserve one accepted connection per listener, at most 60 seconds per session, 64 requests and 1024-byte bodies. Bound total listeners, attempts and retained receipts separately. |
| [Storage](../../docs/operational-architecture.md#81-state-and-consistency) and [document reader](../../app/host/ConfigurationFile.cpp) | A bounded reader provides no durable commit, migration or writer exclusion. Define crash guarantees for each supported filesystem. Never restore an incarnation, grant, secret, open resource or unconfirmed operation. |

The [implementation constraints](../../docs/implementation-architecture.md)
leave services, persistence and networking optional. No global coordinator,
scheduler, new core dependency or installed host API is needed to compare
the following alternatives.

## Candidate designs and costs

| Task | Lower-complexity starting point | Alternative and tradeoff |
| --- | --- | --- |
| 110 | Explicit foreground mode in the optional host, reusing private support. One owner serializes calls with a fresh environment for each request. Refuse busy submissions before acceptance. Keep stop notification independent of the work path. | A separate executable isolates the command surface but adds another target and distribution boundary. A bounded waiting queue absorbs bursts but must own queued inputs, deadlines and cancellation outcomes. |
| 111 | Same-user local control with explicit grants per operation and a fresh endpoint after restart. Expose bounded status with no request contents. | A cross-account broker can serve a dedicated identity. It widens the trust boundary. Defer that choice until the service identity and authorization review. |
| 112 | One bounded file containing a version and the last confirmed position in a fixed example input. Bind the input identity and reject a mismatch. | A transactional embedded store can support multiple writers or records at a dependency, migration and maintenance cost. Neither design makes a remote effect atomic with local progress. |
| 113 | One lifecycle behind thin adapters to Windows Service Control Manager and Linux systemd. Separate setup, runtime and control permissions. | A wrapper simplifies reuse of a foreground executable but adds a process, readiness translation and orphan cleanup. |
| 114–115 | Reuse the protected scalar fixture and its independent effect count. Establish each fresh session explicitly. | A new operation would need new contracts and an independent oracle. A general administration protocol is outside M11. |

## Failure and authority checks

1. Inject failure after each acquisition. Publish readiness only after
   successful setup. Close admission before draining. Synchronize competing
   stop and submit at a test barrier. Every request must be refused before
   acceptance or accounted for exactly once by the owner.
2. Hold an invocation past the observer deadline. Verify that pending work
   remains visible, resources stay owned and no second owner starts on
   those resources. Release the barrier, observe completion, retire call
   authority and leases, then stop the environment. Avoid sleep-based oracles.
3. Exercise stale descriptors, wrong peer, missing and revoked permissions,
   repeated control operations and saturated data admission. A stop request
   must remain observable without granting the caller an invocation.
   Reject attempts to use the remote scalar session as local control.
4. For a checkpoint, test missing, truncated, oversized, stale, future and
   corrupt records, symlink or reparse redirection, disk exhaustion and
   simultaneous writers. Interrupt before and after each persistence
   boundary. Verify either a documented complete generation or explicit
   refusal. Preserve incompatible state for operator recovery.
5. The [existing integrated scenario](../../docs/isolation-distributed-qualification.md)
   takes 41 and returns 42. The [fixture](../../examples/sdk-consumer/RemoteInstanceConsumer.cpp)
   checks a separate call counter. Require zero effects on proven refusal,
   one on confirmed success and one in the controlled lost-reply case.
   A client missing the reply must still report uncertainty. After restart,
   require fresh incarnations and repeat peer checks and verify no
   automatic replay. The lab counter is an oracle, never a production
   reconciliation guarantee.

## Qualification facilities and gaps

The [CI matrix](../../.github/workflows/ci.yml) builds on Windows and
Linux. The [remote driver](../../examples/sdk-consumer/RemoteInstanceRun.cmake)
starts two processes with a shared fixture directory. Its loopback cases
remain useful regression evidence. Neither a supervised installation nor
two independently networked machines follows from this setup.

| Gate | Feasible experiment after authorization | Evidence still required |
| --- | --- | --- |
| E05, Tasks 113 and 117 | Two disposable OS installations with functioning service managers. Record initial state and separate setup rights from restricted runtime identities. Test start, readiness, stop, refusal, restart, failed startup and removal. Repeat from extracted packages. | Actual per-OS manager events correlated with host state, identity class, exit status, resource cleanup and absence of residual auto-start entries. |
| E06–E07, Tasks 114–115 and 117 | Independently booted Windows and Linux hosts on an isolated private network. Swap client and server. Restrict connectivity to the test peer and endpoint. Provision public trust material, pins and fresh descriptors out of band. Keep private keys on their originating hosts. | Matching build identities, run and request labels, role-specific outcomes and effect counts. Include wrong trust, pin and grant, partition before dispatch, lost reply after effect, cancellation and fresh-session restart. Repeat from installed artifacts. |

No authorized pair or service test facility has been demonstrated here.
Candidate A is a pair of disposable VMs on a private switch with separate
kernels, snapshots and independent service managers. Candidate B is two
dedicated physical hosts, useful for hardware timing but costlier to
isolate and restore. A dual-boot sequence, two loopback processes or
two unrelated runner logs cannot establish simultaneous cross-host operation.

Before use, obtain explicit machine and network scope. Keep a test-owned
inventory. On both success and failure, stop test processes, remove only
the test service registrations, trust material, rules and state, verify
the original baseline and discard disposable environments. Retain sanitized
receipts without keys, personal paths, addresses or private logs.
E05–E07 remain open. Task 114 needs test readiness before execution.
The facility gap does not prevent foreground design.

## Measurement plan for E09

Reuse the [host allocation probes](../../benchmarks/HostAllocationBenchmarks.cpp)
for parsing and the [existing measurement boundaries](106-security-resources.md).
Parser allocations alone cannot estimate resident memory. Separate setup
from operation and report absolute totals as well as paired differences.

| Trial | Reference and observation |
| --- | --- |
| Startup and idle | Compare the same enabled profiles with and without the resident owner. Time readiness separately from the first request. Sample idle CPU, wakeups, threads, handles or descriptors, working set and private memory at documented intervals. Include an idle harness control. |
| Repeated execution | Run equal inputs and validate every result. Compare fresh processes with one resident process over 1, 64 and 1024 operations. Separately compare the same in-process operation with and without dispatch. Split finite sessions at their limits and account for every negotiation. |
| Pressure and teardown | Hold one operation at a barrier. Test capacity minus one, capacity and capacity plus one wherever defined. Count accepted, refused and completed work, stop latency, resource peaks and residuals after repeated fresh starts. Include startup rollback. |
| Storage and network | Separate encoding, write, durable commit and recovery. Record bytes and filesystem assumptions. Separate connection, authentication, operation and reconnect. Report loopback and real network samples independently. |

Use paired Release runs with IPO disabled, alternate order, collect
multiple samples and report toolchains, inputs, dispersion and limitations.
Keep timing and allocation executables separate with positive tracking
controls. Report C++ allocation attempts separately from OS, TLS and child
costs. Trial sizes are experimental inputs. No measurements or timing
thresholds are implied by this review.

## Next decision

Task 110 needs the foreground entry point, ownership model, admission
policy and stop semantics selected before code. The comparison above
does not approve them. Tasks 111–114 retain their own control protocol,
identity, durability, provisioning and security decisions. Reconcile
the approved decisions and actual facility evidence at Task 118.
