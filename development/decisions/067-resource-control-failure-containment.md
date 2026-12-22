# Round 63 — Resource Control and Failure Containment

Task 067. Maintainer approval: RES-63-01 through RES-63-12, 2026-12-22.
Preceding [Task 066 closure](https://github.com/GProcess/universal-engine/pull/60#issuecomment-7970118129).

| ID | Approved decision |
| --- | --- |
| RES-63-01 | Optional versioned module reusing existing foundations. |
| RES-63-02 | Explicit separate mediated profiles; preserve closed profiles, no fallback. |
| RES-63-03 | First resource: bounded sequential read of a host-owned file. |
| RES-63-04 | Opaque identifiers bound to the session and owner. |
| RES-63-05 | M03 pre-dispatch and effect-time authority. |
| RES-63-06 | Versioned bounded framing, exact correlation, one active request, reject invalid/replayed requests. |
| RES-63-07 | Per-operation, request-count, cumulative-byte and deadline limits; conservative accounting. |
| RES-63-08 | Explicit private native Windows/Linux channel; no resource descriptor transfer. |
| RES-63-09 | Synchronous mediation and explicit ownership; no mandatory worker/global service. |
| RES-63-10 | Not executed, completed and indeterminate outcomes; no automatic retry. |
| RES-63-11 | Invalidate failed sessions, controlled termination/cleanup and separate resources. |
| RES-63-12 | Native positive/negative, quota, authority, disconnect, cleanup, performance/allocation and pre/post archive qualification. |

## Initial mediation increment

The versioned read protocol carries only session, resource and strictly
increasing request labels plus a bounded byte count. The host chooses the
exact resource association independently of those labels. The initial
single-resource session uses existing framed endpoints and M03 protected
effects. It reserves the full requested amount before performing the effect
and never refunds it. Any invalid or uncertain exchange closes the channel.
It has no native isolation admission or child termination mechanism yet.
Do not select a mediated native profile or execute an untrusted subject
until the independent Windows and Linux admission/channel proofs exist.

## Native mediated profiles

The next increment composes separate versioned Linux and Windows profiles
with the initial read session and native supervision. The host chooses an
exact exchange count within its quotas, supplies the stable typed operation,
and approves both admission gates. Linux uses one explicitly inherited stream;
Windows LPAC uses one explicitly inherited pipe handle. Failure terminates
and collects the child, with cleanup errors distinct from effect uncertainty.
The paired timing and allocation benchmarks compare identical native work
with and without the public owned-snapshot copy. Qualification is required
before integration; existing closed profiles are not broadened.
