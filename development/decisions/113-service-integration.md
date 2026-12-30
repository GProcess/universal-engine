# Task 113 — Explicit native service integration

The maintainer [approved SV-113-01–05 A](https://github.com/GProcess/universal-engine/issues/159).
Base main `e53a7247902406f56ccaf3bf01b48ed3e188a62e`; [optimization closure](https://github.com/GProcess/universal-engine/pull/158#issuecomment-8229922849).
Preserve [M11](m11-task-plan.md), [foreground](110-foreground-host.md),
[control](111-local-control.md) and [checkpoint](112-checkpoint.md) contracts.

## Scope

- SV-113-01: Private native adapters in the optional passive host, using
  the existing ForegroundHost owner. No installed C++ API, dependency,
  second lifecycle or default activation.
- SV-113-02: Report native readiness only after the actual startup
  assembly and cleanup. Wait for a supervisor stop without polling.
  Report terminal success only after confirmed stop. Startup, notification,
  observer or cleanup failure does not become success.
- SV-113-03: Fixed dedicated restricted service identities. On Windows,
  the UniversalEngine SCM own-process service uses the virtual account
  NT SERVICE\\UniversalEngine; compare the actual token user SID,
  reject elevation and privileges other than SeChangeNotifyPrivilege.
  On Linux require the universal-engine account and its primary group,
  no root saved/effective/real identity, other supplementary groups,
  capabilities or privilege escalation. Unavailable identity evidence
  refuses the operation. Manager permissions remain separate from
  existing one-use same-user peer grants.
- SV-113-04: Only an explicit administrator-managed service registration
  may start the host. The executable never installs, enables, starts or
  removes itself. No open TCP/UDP listener. Restrict the installed binary,
  configuration and supervisor definitions against runtime writes.
- SV-113-05: Start one fresh idle owner. No inherited grant, persisted
  session, checkpoint recovery, arbitrary command execution or automatic
  replay. The existing operator checkpoint commands are unchanged.

The Windows dispatcher owns the stop event and callback context until
it returns. SCM status uses START_PENDING, RUNNING, STOP_PENDING and
STOPPED with generic failure code 1. The handler signals the event;
it does not perform foreground work or wait on termination. The Linux
adapter uses a bounded Unix datagram notification to NOTIFY_SOCKET,
including abstract addresses, with Type=notify and NotifyAccess=main.
SIGTERM and SIGINT are blocked before assembly and consumed synchronously
by the standalone service process. No signal handler calls C++ owner code.
Successful notification is not proof of actual manager observation.
Neither adapter adds a thread or polling loop of its own.

The initial supervised profile is deliberately idle. Existing separate
foreground input and local-control modes are not automatically attached
to it. The optional service is a real platform lifecycle, not a general
administrator, scheduler or cross-account broker.

## Provisioning boundary and required evidence

No service/account is installed by building or running unit tests.
[SV-113-Q01 A](https://github.com/GProcess/universal-engine/issues/159#issuecomment-8230253539) explicitly authorizes real manager trials
on disposable GitHub-hosted Windows/Linux runners only. The existing CI
Release MSVC and GCC jobs execute the platform drivers on same-repository
integration and main qualification, without adding a workflow or matrix
role. Direct execution outside the authorized repository and GitHub-hosted
environment refuses before provisioning. All setup, bounded observation,
negative trials and cleanup must pass; unavailable facilities fail the gate.
The optional preflight checks driver syntax and exercises the real manager
only for direct service source/driver changes, in the existing native jobs.
This catches provisioning or platform errors before full integration; these
diagnostic receipts do not substitute for the protected integration gates.
The Windows and Linux integration trials use the actual full Release builds.
The Linux manager fixture records its own SERVICE_RESULT, EXIT_CODE and
EXIT_STATUS in the journal through a restricted ExecStopPost, correlated by
invocation ID; this preserves termination evidence across unit collection.
On Linux use a protected static account/group and a systemd unit with
Type=notify, NotifyAccess=main, User=universal-engine,
Group=universal-engine, NoNewPrivileges=yes, CapabilityBoundingSet=
(empty), AmbientCapabilities= (empty), RestrictAddressFamilies=AF_UNIX,
ProtectSystem=strict, ProtectHome=yes, PrivateTmp=yes, PrivateDevices=yes,
UMask=0077, Restart=no and a protected absolute ExecStart pointing at
the exact host binary and service argument. Do not enable the unit.
On Windows use an own-process demand-start service with the exact
UniversalEngine name, virtual account NT SERVICE\\UniversalEngine,
explicitly restricted required privileges (SeChangeNotifyPrivilege),
and protected absolute quoted binary path with service argument.
Do not start under LocalSystem or the interactive administrator.

Prepare valid and invalid bounded configuration documents outside the
runtime identity's write permissions. Verify the initial absence of the
test registration/account; refuse to overwrite any existing registration.
For both managers, record actual start result, readiness/status,
runtime identity and privileges, same-process idle resource observations,
stop completion, fresh restart with changed process identity, startup
failure with invalid configuration and no successful readiness, refusal
under an incorrect runtime identity, explicit removal and final absence
of all test-owned services/processes/account/state. Do not alter unrelated
services, trust material, network policy or existing local state. Preserve
negative results and sanitized receipts. No automatic service recovery
or reboot is needed. A failure to provision or observe the manager
remains an open M11-E05 gate, not a unit-test pass.

Unit/CLI tests exercise real shared owner startup/stop and simulated
notification and observer failures, denied identity, invalid configuration,
repeat startup, argument refusal and direct unsupervised refusal.
These do not replace actual SCM and systemd tests. No local or hosted
qualification result is claimed by this decision record. The drivers retain
actual manager receipts, independent process identity and idle samples;
Windows required privileges are checked through SCM configuration and the
host's readiness-time token check. The Windows wrong-identity control uses
LocalService, not a privileged account. Linux uses nobody only for refusal.
These are idle observations, not controlled resource-budget benchmarks. The current
scope changes no package membership or release version. Keep 1.2.0.

## First real Windows diagnostic correction

[Preflight 52812904658, MSVC job](https://github.com/GProcess/universal-engine/actions/runs/52812904658/job/163479166811)
compiled the service and passed five host and two allocation tests, but
SCM rejected test registration with error 1057 before any service process
started. The fixture removed its staging files. The virtual account was
passed to sc.exe with an empty password argument. Microsoft documents
that [CreateServiceW](https://learn.microsoft.com/en-us/windows/win32/api/winsvc/nf-winsvc-createservicew)
requires a null password pointer for virtual accounts. Use the native API
in the Windows test driver with an explicit IntPtr.Zero, retaining the
same account, demand-start mode, restrictive privileges and independent
SCM observations. This is a plausible correction to the provisioning
fixture, not yet evidence that service startup succeeds. No product
runtime or approved identity change.

## Native SCM success and shell status correction

[Preflight 52814351602, MSVC job](https://github.com/GProcess/universal-engine/actions/runs/52814351602/job/163484049035)
observed successful native registration, restricted service readiness,
fresh processes, cooperative stops, invalid-configuration and wrong-identity
refusals, deletion, and absence of residual registration, processes and
files. The driver printed its success marker, but the shell step failed.
The last native command is the required absence check (SCM error 1060).
GitHub's [PowerShell shell wrapper](https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax)
propagates LASTEXITCODE. Return explicit success only after every trial
and its cleanup have passed; all unexpected status checks and exceptions
remain fatal. No runtime source, service identity or Linux driver change.
The previous job remains a failed gate; qualify the corrected candidate.
