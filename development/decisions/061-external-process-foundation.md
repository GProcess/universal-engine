# Round 57 — External Process Foundation

Task 061. Maintainer approval: PROC-57-01 through PROC-57-12.

| ID | Approved decision |
| --- | --- |
| PROC-57-01 | Optional C++23 adapter, native Windows/Linux backends; no mandatory dependency or global process manager. |
| PROC-57-02 | Trusted programs only; explicit trust, environment and authorization before creation; refuse insufficient conditions. |
| PROC-57-03 | Owned structured absolute executable, separate arguments, explicit environment and working directory; bounded validation, no shell or PATH lookup. |
| PROC-57-04 | Nonexecuting preparation, single consumption and renewed admission; host establishes artifact, ancestry and native dependency stability. |
| PROC-57-05 | CreateProcessW, explicit application, Unicode CRT argument representation and owned exact process handle. |
| PROC-57-06 | posix_spawn with controlled actions, stable pidfd identity, exclusive child collection; refuse unsupported environment. |
| PROC-57-07 | No implicit handle, descriptor or environment inheritance; controlled standard streams, IPC deferred. |
| PROC-57-08 | Exclusive move-only RAII owner, PID informational, preallocate before creation and handle partial failures explicitly. |
| PROC-57-09 | Separate creation, observed termination and native exit data; no implication about business effects. |
| PROC-57-10 | Native immediate/monotonic timed waiting; explicit authorized termination request and separate exit confirmation. |
| PROC-57-11 | No implicit detach; preauthorized abandonment termination/collection, documented possible blocking and host-failure limits. |
| PROC-57-12 | Independent fixture and ownership, admission, argument, inheritance, wait, termination and cleanup tests; paired performance/allocation measurements and full pre/post qualification. |

No confinement, descendant supervision, IPC or untrusted execution is authorized by this task.
