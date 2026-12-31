# Task 118 — Integrated qualification of persistent and distributed operation

On 2026-12-31 the maintainer [approved IQ-118-01 A and IQ-118-Q01 A](https://github.com/GProcess/universal-engine/issues/170#issuecomment-8259342414)
under [M11-P06](m11-task-plan.md). Qualify **1.3.0** with an empty release
suffix. Retain the published v1.2.0 fixtures and the earlier v1.1.0 Runtime
control. No tag or publication is authorized.

## Compatibility and operational limits

[Task 117 closed](https://github.com/GProcess/universal-engine/pull/169#issuecomment-8258484701)
at `c94a46485ecda0b251b2b37b73c54598759878e7`. The [comparison with v1.2.0](https://github.com/GProcess/universal-engine/compare/6e09d5d0479aa3510bc6e4f27f6b97a919a93118...c94a46485ecda0b251b2b37b73c54598759878e7)
adds 31 files and modifies 26 without removal or mode changes. All 98 public
headers and the core sources retain their Git blob identities. The optional
host gains explicit commands. The remote SDK example and driver gain bounded
scenarios. Apply the [minor version rule](../VERSIONING.md) and
[rebuild SDK consumers](../../docs/sdk-integration.md#version-and-abi-stability).
Technical versions remain independent. No general C++ ABI guarantee follows.

Use the existing disposable Windows and Linux runners and private
Windows/WSL 2 pair under one administrator. Scope the additional trials to
`dev/task-118-integrated-qualification` in the same repository targeting
main and its named integration beginning `Task 118 — Integrated qualification`.
Require test-owned resources, verified cleanup and original producer
receipts. No public endpoint, personal machine, paid infrastructure or
additional fault type is authorized.

## Candidate evidence

Keep the [roadmap exits](../../docs/roadmap.md#1842-exit-criteria-and-evidence)
and record actual results on the PR. The version transition requires full
qualification on the PR and on main. Reuse earlier design and facility
reviews within their scope. Bind every new observation to its actual build.

| M11 | Required observation |
| --- | --- |
| E01 | Reconcile the [preflight](109-operational-preflight.md), optional dependencies, trust model and toolchain identities with the actual runs. |
| E02 | Verify [foreground ownership](110-foreground-host.md), failed startup, contention, drain and stop through observed completion. |
| E03 | Exercise [local control](111-local-control.md) with the private launcher, stale and unauthorized requests, lost replies and fresh restart. |
| E04 | Check [checkpoint](112-checkpoint.md) interruption boundaries, generation, inspection, explicit resume, corruption and abandoned stages. Preserve filesystem assumptions. |
| E05 | Require restricted [SCM and systemd](113-service-integration.md) start, restart, refusal, stop and removal with extracted hosts. |
| E06 | Run the [two-host](114-two-host-operation.md) identity, trust, pin, version, missing grant, revocation and quota checks in both directions with fresh identities. |
| E07 | Correlate [recovery](115-interruption-recovery.md) observations for cancellation, loss of reply, termination after effect, partition and explicit reconnection. Check idle controls for replay. |
| E08 | Retain the [security and resource controls](116-security-resources.md) for admission, private state, redaction, finite sessions and authority separation. |
| E09 | Compare paired Release samples with IPO disabled, separate allocation controls, owner lifetimes, checkpoint paths and two-host client timings. Report runner and OS limits. |
| E10 | Verify [installation and migration](117-installation-migration.md) from the original 1.2.0 Runtime, SDK and Applications. Exercise relocation, rollback, state retention and cleanup. Keep unsupported checkpoints away from old executables. |
| E11 | Review all five workflows, required jobs and steps, optional builds, sanitizers, assurance, SDK tests, benchmarks and actual interaction receipts. |
| E12 | Independently audit seven provider ZIPs and thirteen inner archives per phase. Preserve source, attempt, metadata, inventory, sidecar, portable content and hash evidence. |

The installed SDK pair uses 18 sessions per direction with eight expected
server effects. Four ordinary confirmations, two permitted quota requests
and two effects with lost confirmation account for all eight. The partition
must show packet loss and zero server effects. The separate timing pair
uses six idle and six active sessions per direction without fault injection.
These hosted samples do not establish production latency or independent
administrative domains.

## Release boundary

After qualification, prepare the release notes, change inventory and
manifest from the exact main revision. Include nine normal archives and
two Applications archives with their eleven sidecars. Exclude library-only
SDKs, OpenSSL and intermediate peer artifacts. Follow the
[publication procedure](../WORKFLOW.md#61-maintainer-local-official-publication)
only after explicit approval of the qualified revision and assets.
