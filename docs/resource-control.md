# Resource control and failure containment (in flight)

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

The initial increment does not establish a mediated native profile.
Private endpoint inheritance, effective isolation of the mediated subject,
native lifetime/termination, and paired qualification remain mandatory.
