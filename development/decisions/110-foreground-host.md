# Task 110 — Long-lived foreground host

The maintainer [approved FH-110-01 A, FH-110-02 A and FH-110-03 A](https://github.com/GProcess/universal-engine/pull/152#issuecomment-8219872910).
Base main `f7abb28ce9317a85b8a24ef19ed9f7d2a634b837`. Preserve the [approved M11 plan](m11-task-plan.md),
[preflight](109-operational-preflight.md) and [host assembly](092-host-assembly.md).

## Scope

- FH-110-01: Explicit foreground mode of the optional existing host.
  Immutable run configuration, a private noncopyable owner and fresh
  per-request Environment. No installed C++ API, automatic activation,
  new authority, deployment or new mandatory core dependency.
- FH-110-02: One active synchronous submission, zero waiting slots.
  Admission and close share one mutex. The callback runs outside that
  mutex. Stop notification does not compete for admission.
- FH-110-03: Drain refuses new work and allows accepted work to finish.
  Stop additionally sets a cooperative cancellation flag. The observer
  deadline only bounds observation, never proves completion or triggers
  escalation. No detached threads.

The private owner begins Created. Startup assembles and retires a fresh
environment before publishing Ready; a failed probe rolls back before
publishing Failed. Startup is synchronous; control is refused until Ready.
The caller owns its threads and must join all calls before destruction.
A work callback is trusted, synchronous and cannot retain the environment,
context or cancellation reference. It must not wait for its own completion.
After a failed or cancelled callback, the environment is stopped and
destroyed before admission is released. The callback reports its own outcome;
a stop request alone cannot turn completed work into cancellation.

The explicit command `universal-engine-host foreground [--config PATH]`
reads only ASCII check, drain or stop lines from standard input (LF or CRLF).
It waits for input without a polling loop. Each check assembles and cleans
an empty environment and reports completion. EOF at a line boundary drains;
partial or overlong input is refused without echo. The local input adapter
is sequential: private concurrent control is tested independently, not
exposed as IPC or a signal-handler guarantee. No external control, storage,
network listener or service manager integration is included.

## Qualification plan

Existing host and CLI tests gain repeated assembly, startup failure,
saturation, drain versus cancellation, expired observation, terminal state,
reentrant submission, an independent termination observer, competing
startup/close/submit at latches and bounded input controls. An uncooperative callback can report confirmed completion despite
a stop request. Compare equivalent assembly counts with and without the
resident owner in the existing allocation and separate timing roles, using
five alternating timing samples at 1, 64 and 1024 checks. These are
in-process assembly comparisons, not process startup or OS idle costs.
The existing parser positive allocation controls remain. Collect actual
measurements, full native and assurance results and independent archive
inspection before integration. No passing test or archive evidence is
claimed by this record.
No local formatter or full repository checkout is available in this session;
the development lane is the first qualification dependency.

Version remains 1.2.0. Tasks 111–118 and the publication gate are unchanged.
