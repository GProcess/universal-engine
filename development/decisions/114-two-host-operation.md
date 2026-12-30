# Task 114 — Two-host operation

The maintainer approved [TH-114-01 A and TH-114-02 A](https://github.com/GProcess/universal-engine/issues/161)
on 2026-12-30. Apply the [M11 plan](m11-task-plan.md) and
[operational preflight](109-operational-preflight.md). The [Task 113 baseline](https://github.com/GProcess/universal-engine/pull/160#issuecomment-8232951092)
is e7e7ca4611ba52799285b61b5e5646ddf0594b6a. Keep version 1.2.0.

## Scope and evidence

Extend the [optional SDK example](../../examples/sdk-consumer/RemoteInstanceConsumer.cpp).
An installed host command would widen the default command surface. A
persistent certificate store would require lifecycle and cleanup policies.
The selected example keeps fresh keys in the originating processes and
exchanges public descriptors through a trusted, bounded test controller.
It preserves the installed API, wire format, local grants and default
loopback tests. Neither extraction nor the passive service opens a port.

TH-114-Q01 selected hosted feasibility. [Q02 A](https://github.com/GProcess/universal-engine/issues/161#issuecomment-8234427500)
authorized a disposable Windows runner and Linux WSL 2 guest. The
[readiness trial](https://github.com/GProcess/universal-engine/issues/161#issuecomment-8234618019)
demonstrated two private TCP directions, distinct kernels and cleanup.
[Q03 A](https://github.com/GProcess/universal-engine/issues/161#issuecomment-8234644276)
authorizes product trials with stronger isolation and verified cleanup
for the Task 114 PR and its integration on main. The development run
[52838811209](https://github.com/GProcess/universal-engine/actions/runs/52838811209)
also passed the applicable policy, formatting, MSVC and GCC checks on
the earlier probe. Its temporary trigger is removed in this increment.

## Hosted qualification

The [CI workflow](../../.github/workflows/ci.yml) limits this trial to
the trusted Task 114 PR branch and its explicitly named integration
commit. The Windows Release consumer needs the GCC Release producer.
Both use the same tested checkout. The one-day intermediate artifact
is outside the distribution profiles. Verify its run, attempt-specific
name, repository, ID, provider digest, size, inventory and executable
hash before use. Only the download step receives a read token. Confirm
the actual digest again in the guest. The normal Windows job supplies
the native MSVC example and authenticated OpenSSL kit.

The [driver](../../.github/scripts/probe_two_hosts.py) refuses existing
WSL state and checks the Ubuntu image digest before import. During the
trial keep the Windows peer route alone in the guest IPv4 main table.
Require an explicit private address and verify each server's listener
against its process. Scope temporary Windows rules to the private
interface, peer and port. Carry public descriptors outside the tested
TCP route through separate per-process directories. Retire both processes,
rules, guest registration, configuration and staging files. Missing
evidence or cleanup fails the trial. A failed transfer does not cause
the controller to replay a request.

For each server assignment, require one 41 to 42 result, refuse a wrong
pin, trust anchor, incarnation and contract version, distinguish absent
and revoked authority, allow two requests under a quota of two and
refuse a third. End with a fresh successful session. Compare both role
receipts and independent invocation counts. Reject duplicate pins or
incarnations. The revoked scenario has zero measured effects but the
caller still sees an indeterminate outcome.

The pair shares one trusted administrator. It cannot demonstrate separate
administrative domains, physical separation, WAN performance or resistance
to a malicious host. An unavailable guest is a missing facility. Never
substitute loopback for the two-host requirement. Actual evidence belongs
in the PR receipts. Keep interruption work in Task 115, resource analysis
in Task 116 and installed repetitions for E05 and E06 in Task 117.
