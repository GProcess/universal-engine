# Task 115 — Interruption and recovery

Base `eff496912618606c1fdc119dd8967ef1dcbbe29a`. Apply the [M11 plan](m11-task-plan.md),
[109 fault model](109-operational-preflight.md), [111 local control](111-local-control.md),
[112 checkpoint](112-checkpoint.md) and [114 hosted boundaries](114-two-host-operation.md).
[Task 114 closed](https://github.com/GProcess/universal-engine/pull/162#issuecomment-8236437329).
The maintainer [approved IR-115-Q01 A](https://github.com/GProcess/universal-engine/issues/163#issuecomment-8236884635)
for the isolated hosted Windows and private WSL 2 pair on 2026-12-30.
No readiness repetition, external host, paid resource, local machine,
public endpoint, service provisioning or wider network interruption.

## Evidence contract

Preserve the optional SDK, private credentials, finite deadlines, explicit
grants, public-only out-of-band descriptor exchange and passive host.
No change to the core API, wire, checkpoint, dependency or version.
Use the [operator walkthrough](../../docs/remote-distributed-interaction.md#interruption-and-explicit-recovery-walkthrough)
with existing local-control and checkpoint process tests. The checkpoint
cannot account for network effects.

For each server assignment, refuse before effect, confirm 41 to 42,
suppress a reply after an effect, terminate a server at an independently
observed effect marker before its reply, authenticate a fresh idle pair
without replay, then explicitly invoke. Cancel before sending and cut
client-to-server TCP at the authenticated test endpoint. Both peers
signal readiness through the controller before the filter is installed.
Require actual packet-drop counter increase, server timeout with no
dispatch, and independently observed client outcome. Restore the exact
test rule and require a fresh idle session and explicit request.

The [fixture](../../examples/sdk-consumer/RemoteInstanceConsumer.cpp) and
[controller](../../.github/scripts/probe_two_hosts.py) use distinct private
directories. The server marker is a test oracle, not durable production
reconciliation. It survives the fixture process, not a host or power
failure. The controller checks every paired outcome, cumulative effects,
fresh pins and incarnations and exact test-owned cleanup. A shared
administrator remains trusted. No separate administrator, WAN, power loss
or installed-artifact claim follows from the hosted pair.

## Qualification

The existing loopback regression inventory is retained and extended with
pre-send cancellation and idle-session controls. The Task 115 hosted matrix
runs only on its authorized trusted PR and exact integration title.
Require the real endpoint partition and process termination on both
role assignments; missing facility, counter, marker or cleanup fails
closed. Check the actual full protected workflows, independently audit
original archives and guest binary, and qualify fresh main because CI
inputs changed. Resource campaign remains in 116 and installed repetitions
in 117. No release. Actual evidence belongs in PR receipts.
