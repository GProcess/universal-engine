# M05 — Native Extension and Integration task plan

Approved by the maintainer on 2026-12-21, before implementation of Task 051.
Target product version: 0.4.0. Latest official release: v0.3.0.
The [canonical roadmap](../../docs/roadmap.md#83-implementation-tasks)
defines the ten approved task identities, scope, deliverables, prerequisites,
execution order and exit-criteria evidence mapping (051–060).

The agreed order is ABI foundation and negotiation, then discovery/trust
and dependency resolution before native loading, then activation and
coherent publication/invocation, then lifetime/removal before replacement,
and finally integrated qualification. Preserve all earlier approved
architecture and security constraints. M05 does not authorize untrusted
native execution or introduce a general confinement system.

The maintainer separately approved ABI-47-01 through ABI-47-12 for Task 051;
see [Round 47](051-native-c-abi-foundation.md). Later material contracts
require separate approval. Integrated milestone qualification and official
publication are distinct gates; no version advance is authorized by planning.
