# Linux native isolation profile 1.0.0 (in-flight)

Task 066 introduces a separate optional profile selected explicitly through
`LinuxNativeProfileV1`. The [strict portable profile](isolation-admission.md)
and [Windows LPAC profile](windows-lpac.md) are unchanged.

The initial increment does not execute programs. The owned request supplies
the exact bounded ELF bytes, SHA-256, environment revision, virtual address
space limit, CPU seconds and supervision milliseconds. The Linux x86-64
preparation checks a static ELF64 executable (no interpreter or dynamic
segment, nonexecutable stack and executable entry in a file-backed segment).
It copies the image into an executable memfd, seals writes, size and
execution mode, checks close-on-exec and mode, and hashes the exact descriptor
using kernel AF_ALG SHA-256. No disk pathname or weak hash fallback is used.
The size is bounded to 128 MiB. This is native image preparation only,
not an admission receipt or a guarantee of effective isolation.

The independent SDK test checks request defaults and refusal, SHA-256 of
the known vector abc, malformed ELF rejection, wrong digest, actual
sealing, denied writes, truncation and removal of execute mode, move
ownership and descriptor re-verification. No fixture is executed.
Other platforms refuse the native operation.

The approved subsequent confinement gates remain mandatory: unprivileged
bootstrap, Landlock, Seccomp, limits, descriptor and environment isolation,
renewed authorization, exact descriptor execution and supervision.

## Trusted bootstrap preparation

The next increment owns an atomically acquired pidfd and a private control
socket. The trusted child runs a bounded x86-64 raw syscall bootstrap with
signals blocked, a parent-death signal, verified unprivileged identity, no
new privileges, exact address-space, CPU, core-file, descriptor and file-size
limits, an empty Landlock ABI-3 filesystem ruleset, and a default-deny
Seccomp filter. It closes all inherited descriptors except the exact sealed
image and private control channel, both close-on-exec. The host must provide
exclusive descriptor and child-reaping ownership, a stable nonprivileged
calling thread and immutable trusted system policy, including a non-piped
core pattern. Missing support refuses the profile.

Every execveat is directed to a Seccomp user-notification listener transferred
to the host. The child closes its copy and reaches a kernel-blocked request;
the parent validates its exact identity and syscall arguments, renews authority,
and reverifies the same sealed image and notification. The bootstrap never
continues the notification in this increment; all paths terminate and reap
through the owned pidfd or report cleanup uncertainty. The host remains
sanitizer-instrumented; only the bounded post-clone raw syscall path avoids
inherited sanitizer-runtime calls. No subject execution is authorized.
