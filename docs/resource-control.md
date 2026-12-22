# Resource control and failure containment

The optional read mediation foundation reuses M03 protected invocations
and the bounded M06 boundary frame. It is not a native sandbox or an
admission receipt. Existing closed Windows and Linux profiles are unchanged.

The read protocol version 1.0.0 has separate request and reply semantic
identities, big-endian unsigned labels for session, resource and request
(each 64 bits), and a 32-bit requested byte count. Reply data follows the
24-byte echoed identity. The maximum read is 4096 bytes; unknown versions,
wrong identities, empty or oversized requests, excess reply bytes and
malformed frames are refused. Labels do not confer authority and are not
native handles. The host binds a private channel to a single resource and
chooses nonzero session/resource labels; session labels must not be reused
within the relevant host lifetime. Requests start at one and increase by one.

The host owns the file through a stable M03 ProtectedOperation with the
typed FileReadAccess operation. Resource acquisition is trusted and must
establish an ordinary file suitable for bounded sequential reads; no path
or native resource descriptor comes from the subject. M03 invocation
admission and live effect-time grants remain mandatory. A ReadSession
borrows the exact stable operation, owns the endpoint and serializes
operations on the calling thread. The host must keep the association alive,
not concurrently mutate it, and perform native supervision separately.

The session checks a monotonic deadline, per-request bytes, request count,
and total reserved bytes. The entire requested count is reserved before
the effect and is not refunded even for a short read or refusal at effect
time. This conservative policy bounds consumption without treating a failed
reply as rollback. A successful receipt means the host completed the read
and handed a full frame to the native transport, not proof of peer receipt.
A failure before the typed effect entered is not executed; a failure after
entry is indeterminate. Any failed exchange invalidates the channel. The
deadline is checked at boundaries; the synchronous native file read itself
is not guaranteed interruptible. No retry or ambient resource authority.

The separately selected LinuxReadProfileV1 and WindowsReadProfileV1 reuse
native isolation preparation and verification. Linux x86-64 admits only the
private stream on fd 5, with read/write restricted to that descriptor and no
resource descriptor transfer. Windows LPAC inherits only the private pipe
through its explicit handle list and provides its numeric channel handle in
the fixed environment. Closed profiles retain their original admission rules.
Both require a host-selected exact number of exchanges within the quota and
use a bounded supervision deadline. On exchange failure the channel is
invalidated and the native child is stopped and collected; cleanup errors are
reported separately from effect uncertainty. No automatic fallback or retry.
The paired Release benchmarks compare the trusted immutable snapshot path
against the public owned snapshot path with the same native child, two reads,
M03 invocation, policy gates and reply validation. Acquisition and setup are
outside the measured scope; seven interleaved pairs follow two warmups.
