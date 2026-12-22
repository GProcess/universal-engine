# Round 61 — Windows Isolation Backend

Task 065. Maintainer approval: WIN-61-01 through WIN-61-12, 2026-12-22.
Task 064 [closure](https://github.com/GProcess/universal-engine/pull/57#issuecomment-7960568238).
[Approval receipt](https://github.com/GProcess/universal-engine/pull/58#issuecomment-7960843963).

| ID | Approved decision |
| --- | --- |
| WIN-61-01 | Optional native Windows backend; no new mandatory portable-core dependency. |
| WIN-61-02 | Prefer less privileged AppContainer (LPAC) over ordinary reduced-privilege processes. |
| WIN-61-03 | No elevation or implicit ambient authority. |
| WIN-61-04 | Use native Job Objects for supported limits and process-tree containment. |
| WIN-61-05 | Create suspended, establish and verify protection before subject execution. |
| WIN-61-06 | Bind exact executable, dependencies, launch plan and owned native preparation. |
| WIN-61-07 | Explicit, minimal handle inheritance only. |
| WIN-61-08 | Deny unauthorized direct resource access; explicit host mediation. |
| WIN-61-09 | Refuse profiles with any unestablished mandatory consumption ceiling. |
| WIN-61-10 | Renew authority immediately before starting the same verified preparation. |
| WIN-61-11 | Controlled cleanup and containment of descendants. |
| WIN-61-12 | Native positive and negative controlled tests, lifetime/race checks, performance and allocation evidence. |

## Native proof obligations

Use [LPAC](https://learn.microsoft.com/windows/win32/secauthz/implementing-an-appcontainer),
[process creation attributes](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-updateprocthreadattribute)
and [Job Objects](https://learn.microsoft.com/windows/win32/procthread/job-objects)
only for the guarantees they actually establish. Validate native token
identity, capabilities and LPAC classification, immutable launch preparation,
handle inheritance, job membership and effective resource limits. A suspended
process is not an admission receipt. No arbitrary launch before every
required guarantee is established and current host authority is renewed.
No untrusted subject runs in incomplete implementation increments.

The portable profile remains unchanged. Job commit memory is not all
aggregate memory consumption. Job user-mode time is not total user plus
kernel CPU time. Active process count is not open resource count.
[Basic](https://learn.microsoft.com/windows/win32/api/winnt/ns-winnt-jobobject_basic_limit_information)
and [extended](https://learn.microsoft.com/windows/win32/api/winnt/ns-winnt-jobobject_extended_limit_information)
job limits do not establish an arbitrary hard ceiling on all open native
resources or writable storage. An observed handle count is not enforcement.
Do not set EnforcedLimits from these partial primitives, and do not silently
reinterpret or weaken the required profile. Actual executable admission
requires all remaining proof obligations, or an explicitly approved separate
versioned profile with precisely defined semantics. The complementary
Round 61 approval below authorizes such a separate profile.

The initial increment prepares and queries an empty unnamed job with native
commit-memory, user-mode time, active-process and kill-on-close limits. It
provides no process-creation or resume operation, no handle export and no
portable protection receipt. The native job values are deliberately named
after the Windows semantics rather than copied from the full-profile limits.
This increment alone does not close Task 065.

The follow-up increment adds conservative full-profile preflight refusal
before any native operation, including both trust classifications and
initial authority. The empty job must remain empty and noninheritable.
A native token observation helper verifies primary token type, AppContainer
and LPAC classification, the exact expected package SID, zero capabilities
and no elevation; unsupported token queries fail closed. These observations
are not proof of all privilege or resource restrictions. The native negative
test queries the actual host process token with an unrelated SID, without
creating a subject. Neither primitive can authorize or resume execution.

## Complementary decisions — approved 2026-12-22

| ID | Approved decision |
| --- | --- |
| WIN-61-C01 | Preserve the complete strict portable profile without modification. |
| WIN-61-C02 | Introduce an independently identified and versioned, explicitly selected Windows profile with precisely scoped native guarantees and documented residual risks. |
| WIN-61-C03 | Refuse execution whenever the selected profile's required protections cannot be established; no automatic substitution. |

The initial Windows LPAC profile is deliberately separate from
`SProtectionProfile`. It admits a single executable with no arguments,
a caller-provisioned registered package identity, and a host-attested
immutable bootstrap/environment. Native guarantees are LPAC primary
token with zero capability SIDs, low integrity and no elevation;
no caller-inherited handles; Job Object association at creation, one
active process, aggregate job commit-memory and job user-time limits,
and kill-on-close; explicit environment, pinned local executable with
SHA-256 and file identity; renewed authorization and re-verification of
the same suspended process before resuming; supervised wall wait and
termination on expiry. These native limits are not the strict profile's
total memory, total CPU, hard elapsed time, open-resource or storage
ceilings. LPAC allows OS-granted and provisioned package resources,
including its own writable data; it is not an all-resource deny policy.
The trusted host must provision a dedicated package and immutable
bootstrap directory and attest the effective environment. The backend
does not claim to defend against privileged or concurrent hostile host
actors, arbitrary system policy changes, malicious bootstrap libraries,
or OS vulnerabilities. No mediation channel or general resource grants
are included in the initial native profile.

The effective LPAC distinction is checked on the actual duplicated token
with three documented AccessCheck operations: exact package grant, ordinary
application-packages denial and restricted application-packages grant. An
ordinary AppContainer control is created suspended and never resumed. It
must be rejected at the ordinary-package check and terminated with confirmed
exit. Native-query errors and unexpected access results remain refusals.

The Windows administrator-host qualification exposed an ordinary AppContainer
whose token remained marked elevated. A restricted primary source is therefore
constructed from the current host using LUA_TOKEN and DISABLE_MAX_PRIVILEGE,
with an explicit non-elevation check before CreateProcessAsUserW. Subject
non-elevation is independently verified before resumption; neither check is
weakened. The ordinary negative control uses the same source, and no retry
with the original unrestricted token is allowed.

Hosted Windows qualification subsequently established the intended token
checks and final authorization, but CRT-based controlled children either
expired or returned STATUS_DLL_INIT_FAILED (0xc0000142). The native fixture
is therefore reduced to a headless Win32 entry point with no CRT startup,
retaining environment, access and child-creation checks. The sleeping
fixture must first exit normally with a longer supervision interval and
then expire with a shorter interval. This is a more specific independent
qualification fixture, not a new resource grant or evidence of arbitrary
runtime compatibility. The exact failing DLL is not established.
