# Round 44 — Events (Task 047)

Status: all twelve material decisions approved by the maintainer on
2026-12-21. The Task 047 pull request and post-integration evidence
determine qualification and closure.

| Decision | Approved contract |
| --- | --- |
| EVT-44-01 | Optional independent local sources and subscriber queues; no mandatory bus, broker, scheduler, callback, worker or protocol. |
| EVT-44-02 | Generic native typed occurrence, including signals; no mandatory envelope, subject, identity or timestamp. |
| EVT-44-03 | Shared read-only payload ownership via shared_ptr<const T> for this mechanism; no payload copies; producer ensures deep stability and valid owned aliases. |
| EVT-44-04 | Explicit subscription and retirement, opaque copyable identity distinct from slot reuse; identity does not retain source or events, handle destruction does not retire. |
| EVT-44-05 | Explicit positive maximum subscriptions and per-subscription capacity; preallocated source slots, individual queues allocated outside distribution lock; ordinary operations do not reallocate. |
| EVT-44-06 | Collective all-or-nothing admission to active subscribers; full queue rejects all; no implicit drop, retry or waiting. |
| EVT-44-07 | Stable noncopyable/nonmovable source with unique owner, fallible Create, Subscribe, Unsubscribe returning abandoned count, TryPublish returning admitted count (zero permitted), TryReceive and Close. |
| EVT-44-08 | Single local mutex and FIFO per subscription, common relative publication order for shared active intervals; multiple publishers and receivers; no global ordering, fairness or real-time guarantee. |
| EVT-44-09 | Permanent close rejects new subscriptions/publications but permits drain and retirement; retirement invalidates identity and releases queued owners outside lock; previously received owners survive; quiescence required for destruction. |
| EVT-44-10 | Existing TResult/native errors, InvalidState for stale/foreign/default identity; explicit saturation, empty, closure, invalid arguments, representability and allocation failures. No implied authority, authenticity or isolation. |
| EVT-44-11 | Deterministic identity, bounds, fan-out, FIFO, saturation, races, lifetime and allocation fault tests; prove no payload deleter runs under the retirement lock in representative test. |
| EVT-44-12 | Paired reference benchmarks, separate timing/allocation, SDK and distribution qualification, English documentation and useful diagrams; no version advance. |

Implementation details: identity uses a private shared allocation plus
slot index; each active slot owns an independent circular queue. A
subscription allocation is prepared outside the mutex, with eligibility
rechecked before insertion. The total theoretical pointer storage must
be representable. These are local implementation choices, not universal
interaction requirements. Streams and advanced flow control remain
separate Tasks 048 and 049.
