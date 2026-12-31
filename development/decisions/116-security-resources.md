# Task 116 — Security and resources

Base [Task 115](https://github.com/GProcess/universal-engine/pull/164#issuecomment-8250799202)
at `64a7446fb097a86ecadba4394261782b193f25c7`. Apply [M11](m11-task-plan.md)
E02, E03, E08 and E09 and the [measurement plan](109-operational-preflight.md#measurement-plan-for-e09).
The maintainer approved [SR-116-Q01 A](https://github.com/GProcess/universal-engine/issues/165#issuecomment-8251196000)
on 2026-12-31. Keep 1.2.0 and the existing public contracts.

## Security review and controls

| Boundary | Invariant and evidence |
| --- | --- |
| [Foreground owner](../../app/host/Foreground.cpp) | A single synchronous admission slot is protected by the owner mutex. Execution releases the lock, destroys its per-request environment and only then releases admission. The [latch test](../../tests/HostTests.cpp) holds one accepted call while 1,024 competing submissions must each report Busy. Drain or stop closes admission. An expired wait cannot certify completion. Join the worker and check the terminal state for both paths. Retain the injected startup and callback failure checks. |
| [Local control](../../app/host/LocalControl.cpp) | A trusted launcher provisions a private inherited channel. Pairing is single-use. The effect checks the operation-specific grant, revocation and deadline. Only a confirmed status operation returns status bits. Retain [wrong peer, key, incarnation, permission, missing receipt and restart tests](../../tests/HostControlTests.cpp). A control acknowledgement cannot certify process exit. |
| [Storage](../../app/host/Checkpoint.cpp) | Require private, stable, trusted ancestors and an exclusive lock. Reject links, damaged state, abandoned staging and stale generations. An unconfirmed replacement requires inspection. Retain [nine interruption boundaries](../../tests/HostCheckpointTests.cmake). Progress contains no credential, grant or remote disposition. A cooperating lock cannot protect against a hostile writer. |
| [Remote session](../../include/ue/instance/RemoteSession.hpp) | Authenticate both peers, check the exact contract, finite deadline and request budget. The executing peer independently issues local authority. A successful connection cannot provision a local grant. Preserve negative identity, quota, replay, revocation and malformed-frame controls. No automatic reconnect. |
| Diagnostics | Check exact output, status and empty success stderr. Reject unknown timing fields and unexpected effect counts. Exercise private malformed input and a missing private configuration eight times each. Do not copy native stderr, secrets, addresses, local paths or raw descriptors into receipts. |

## Resource measurements

The [Release jobs](../../.github/workflows/ci.yml) disable IPO. They retain
the existing fresh-process observations and run the [paired probe](../../.github/scripts/measure_residency.py).
Use a monotonic wall clock. Report nanoseconds with sample counts, median
and range. Use individual paired deltas. There is no timing threshold.

- Compare the default check in fresh processes with the same number of
  validated foreground checks. Use 1, 64 and 1,024 operations and four
  pairs per size with alternating order. Time readiness, first reply,
  remaining replies and drain through exit separately. Include process
  creation, pipe I/O and harness overhead. The resident run has an extra
  startup assembly. Keep direct versus dispatched assembly and status
  gate benchmarks separate. [Allocation tracking](../../benchmarks/HostAllocationBenchmarks.cpp)
  uses its own executable and positive controls. It cannot count TLS,
  kernel, interpreter or child memory.
- Alternate three fresh owners with a blocked Python pipe control.
  Sample after readiness, after a 250 ms idle interval and after 1,024
  owner requests. Record actual observation windows and stop through exit.
  The control omits the work. Windows Get-Process reports processor time,
  handles, threads, working set, peak working set and private bytes.
  Linux procfs reports clock ticks converted to ns, descriptors, threads,
  RSS, high-water RSS, private clean plus dirty bytes and voluntary context
  switches of the main thread. Switches are only a wakeup proxy. No Windows
  wakeup count is claimed. Sampling overhead and OS accounting granularity
  limit comparisons. Check complete pipe closure, timer joins and process
  reap. Compare resource counts within each lifetime. Three restarts and
  sanitizer coverage cannot exclude all leaks.
- [Checkpoint timing](../../tests/HostCheckpointTests.cpp) observes the
  existing synchronous storage boundaries for eight advances. Measure a
  separate verified 40-byte encode, validation, execution, encode plus
  creation, write, flush plus close, replacement, synchronization,
  readback and inspection. Five fresh process inspections must agree.
  Stale resume must leave the bytes unchanged. The Windows replacement
  includes write-through. Its subsequent synchronization marker is a
  no-op. Linux uses file and directory fsync. Retain [filesystem limits](112-checkpoint.md).
- [Session measurements](../../examples/sdk-consumer/RemoteInstanceConsumer.cpp)
  use one client clock. Connect includes TCP and mutual TLS together.
  Session opening then verifies identities, pins, policy and the negotiated
  contract. Time the 41 to 42 operation against a fresh authenticated idle
  control and measure close separately. Alternate order within six pairs.
  The second connection in each pair is a fresh explicit reconnect.
  Credentials, publication and firewall setup are outside these intervals.
  Keep loopback separate from each [private two-host direction](../../.github/scripts/probe_two_hosts.py).
  Each direction requires twelve negotiations, six effects and twelve
  fresh pairs of identities. Require original guest provenance, listener
  ownership, matched receipts and cleanup.

Only the trusted Task 116 PR and its named integration may use the approved
hosted pair under one administrator. No network cut, forced peer restart,
new service installation or external machine is authorized by this decision.
Retain the [prior interruption controller](https://github.com/GProcess/universal-engine/blob/64a7446fb097a86ecadba4394261782b193f25c7/.github/scripts/probe_two_hosts.py)
and its evidence in Git. Installed repetitions need their own Task 117 scope.
Record actual receipts, dispersion and limitations on the PR. CI inputs
changed, so full qualification and original archive audits apply to both
the PR and integrated main.
