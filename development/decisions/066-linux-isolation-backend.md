# Round 62 — Linux Isolation Backend

Task 066. Maintainer approval: LIN-62-01 through LIN-62-12, 2026-12-22,
conditional on Task 065 closure. The condition was satisfied by the
[post-integration qualification](https://github.com/GProcess/universal-engine/pull/59#issuecomment-7967989954).
The [proposal](https://github.com/GProcess/universal-engine/pull/59#issuecomment-7967657576)
records the approved scope.

| ID | Approved decision |
| --- | --- |
| LIN-62-01 | Optional native Linux backend, independent of Windows and the mandatory core. |
| LIN-62-02 | Separate versioned native profile; preserve strict admission and Windows LPAC; no fallback. |
| LIN-62-03 | Initial Linux x86-64 static ELF, one process and thread; no supplied arguments, networking, IPC, dynamic loader or mediation. |
| LIN-62-04 | Owned bounded snapshot, established SHA-256, sealed executable descriptor, exact descriptor launch. |
| LIN-62-05 | Unprivileged trusted bootstrap, checked credentials and capabilities, no_new_privs. |
| LIN-62-06 | Default-deny architecture-specific Seccomp and Landlock; refuse missing protection. |
| LIN-62-07 | Explicit environment, no inherited host descriptors; private bootstrap synchronization only. |
| LIN-62-08 | Owned preparation, renewed authority and re-verification of same preparation; no unsafe post-fork library work or transferable permit. |
| LIN-62-09 | Precisely named native limits, no descendant creation, no claim of strict hard aggregate ceilings. |
| LIN-62-10 | Pidfd supervision, bounded wait, termination and reaping; parent-loss strategy and explicit cleanup uncertainty. |
| LIN-62-11 | No mandatory container engine, root or delegated cgroup; environment-specific refusal. |
| LIN-62-12 | Controlled native positive/negative, lifetime, limits, timeout, SDK, platform, sanitizer, timing/allocation and full distribution qualification. |

## Immutable preparation increment

Use an owned bounded image snapshot, a static ELF64 structural check,
an executable memfd with mandatory write/grow/shrink/exec/seal seals,
close-on-exec and read/execute-only mode. Hash the exact descriptor
with the kernel SHA-256 AF_ALG facility, not a bespoke hash or fallback.
The known independent SHA-256 vector and structural ELF negative
fixtures exercise the native preparation. Missing features fail closed.
This stage cannot start any process. The strict profile is unchanged.

Before enabling controlled subject execution, implement and qualify
the unprivileged bootstrap, descriptor closure, effective Landlock and
Seccomp policy, explicit native limit checks, exact child ownership,
two authorization gates, parent-loss containment and bounded supervision.
Do not infer native confinement from a valid sealed image.

References: [Landlock](https://docs.kernel.org/userspace-api/landlock.html),
[Seccomp](https://docs.kernel.org/userspace-api/seccomp_filter.html),
[memfd](https://man7.org/linux/man-pages/man2/memfd_create.2.html),
[execveat](https://man7.org/linux/man-pages/man2/execveat.2.html),
[pidfd](https://man7.org/linux/man-pages/man2/pidfd_open.2.html).

## Trusted native preparation increment

The bootstrap uses clone3 with atomic CLONE_PIDFD, blocks inherited signal
handlers, validates nonprivileged identity, establishes a parent-death signal,
closes unrelated descriptors, checks exact native limits, installs Landlock
and a default-deny Seccomp filter. All execveat calls produce notifications.
This avoids incorrectly treating a dirfd and AT_EMPTY_PATH as an exclusive
execution constraint: an absolute pathname ignores dirfd. The trusted child
transfers the listener to the host and closes its own copy. The host verifies
the blocked syscall and renews authority, reverifies image and notification,
then terminates and reaps without any notification continuation. No untrusted
subject executes. A future one-shot commit must continue only this trusted
bootstrap request, never a subject-controlled request, and close the listener
so later execveat requests are denied by the kernel. See
[seccomp user notifications](https://man7.org/linux/man-pages/man2/seccomp_unotify.2.html)
and [execveat](https://man7.org/linux/man-pages/man2/execveat.2.html).

## Controlled commit increment

The kernel notification from trusted bootstrap code is the sole commit point.
After renewed authority, host environment, image and notification verification,
send exactly one continuation response and close the listener; never service
subject notifications and never retry a possibly committed response. Use
pidfd poll and waitid to observe the same child, enforce the monotonic deadline,
terminate on expiry, reap and distinguish cleanup uncertainty. The bootstrap
control socket reports returned exec failures and closes on successful exec.
An exit receipt is not a guarantee of entry-point execution.

Qualification host provisioning is limited to disposable GitHub-hosted VMs
with a non-piped core pattern; the runtime refuses unsupported environments
without attempting to alter host policy. The native fixture and SDK prove
controlled normal/negative behavior, deadline and resource controls. This
increment remains unqualified until the full evidence and distribution gates
pass.
