# Task 117 — Installation and migration

The maintainer [approved IM-117-01 A and IM-117-Q01 A](https://github.com/GProcess/universal-engine/issues/168#issuecomment-8254249883)
on 2026-12-31. Base main `950cd910ca3f3fc64a8f84012f0a6b9e0545fca6`. Apply the
[M11 plan](m11-task-plan.md), [Task 116 closure](https://github.com/GProcess/universal-engine/pull/166#issuecomment-8254099178)
and [SEC-STRATEGY C](../../docs/universal-vision.md#6-security-and-governance-across-all-horizons).
Keep 1.2.0. No publication or new mandatory dependency.

## Deployment boundary

Use explicitly selected, distinct protected prefixes and independent private
operator state. Verify the trusted archive identity before extraction. No
automatic installation, elevation, service startup, network listener,
replacement, update agent or replay. The published v1.2.0 tag points to
`6e09d5d0479aa3510bc6e4f27f6b97a919a93118`; it predates the M11
checkpoint feature. Do not pass that state to the previous executable
or claim that it emitted or understood the record.

The candidate checkpoint remains an effect-free workload record, never
a grant, session or remote disposition. Stop owners before switching
prefixes. Compare retained bytes and independently expected generation.
Refuse invalid, stale or ambiguous records. No automatic repair. The
existing durability and trust limitations remain unchanged.

## Qualification contract

- Pin the published Runtime, SDK and Applications inputs used by the
  migration/compatibility scenarios. Distinguish exact revisions even
  at the same development version.
- Qualify actual extracted candidate archives, not build-tree executables.
  Check side-by-side selection, relocation, rollback, retention, explicit
  resume and removal of only test-owned files. Exercise foreground and
  local control from the extracted Runtime with the existing private
  launcher. Repeat restricted native supervisor trials and the installed
  SDK operator walkthrough, including the bounded previously reviewed
  private two-host recovery controls.
- Preserve the existing independently qualified distribution/optional
  configuration matrix, prior application and SDK compatibility, and the
  original artifact audit. Use the existing hosted jobs where feasible.
  The authorized disposable Windows/Linux and private Windows/WSL 2 pair
  remain the only provisioning environments. No public endpoint, wider
  network faults, personal machine or paid resource.
- Record actual evidence, exact candidate and producing attempts in the
  PR; missing environment, cleanup or provenance fails the applicable
  gate. No fresh hardware readiness campaign is needed.

The installed recovery driver reuses the reviewed Task 115 bounded scenarios
from the exact previous implementation. Both peer executables come from the
existing SDK archive consumers, not the native build tree. Stage only the
Linux SDK consumer executable and its exact producing-run receipt; the
Windows SDK consumer verifies that artifact and receipt before the private
trial. Use the existing Distribution matrix and aggregate gates, with a
GCC consumer dependency before Windows consumers and a task-scoped watchdog
for the Windows SDK trial. No new native build or readiness campaign.

This decision record is not a qualification receipt. Task 118 retains
the separate version and integrated qualification decisions.
