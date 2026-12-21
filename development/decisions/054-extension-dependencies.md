# Round 50 — Extension Dependencies

Approved by the maintainer on 2026-12-21. Task 054, M05.

| ID | Approved decision |
| --- | --- |
| DEP-50-01 | Optional resolver independent of loading, activation and operational registry. |
| DEP-50-02 | Existing ExtensionId and SVersion, initially extension targets; extensible categories. |
| DEP-50-03 | Owned typed declarations and explicit schema evolution; strict schema 1 remains dependency-free. |
| DEP-50-04 | Lexicographic major/minor/patch; exact and lower-inclusive upper-exclusive range. No presumed semantic compatibility. |
| DEP-50-05 | Required failure blocks; optional failure diagnosed without weakening security. |
| DEP-50-06 | Explicit host candidate set, one implementation per identity; reject ambiguity, no automatic latest, download or global solver. |
| DEP-50-07 | Exact dependency metadata participates in trust; changed declarations require new evaluation; approved candidates only. |
| DEP-50-08 | Deterministic transitive graph and topological order, canonical identity tie-break. |
| DEP-50-09 | Reject required cycles, self-dependencies and contradictory declarations; omit optional cycle edges deterministically. |
| DEP-50-10 | Owned identities, versions, digests, relations, order and diagnostics; no borrowed retention or load permit. |
| DEP-50-11 | Explicit limits, iterative algorithm, allocation failures handled without partial publication. |
| DEP-50-12 | Graph, constraints, absence, ambiguity, cycles, deterministic order, trust, limits, allocation failures; installed SDK and multi-size benchmarks, full pre/post qualification. |

Initial implementation uses schema 2 with 16 dependency declarations and
8192-byte input limit, and at most 128 assessments per resolution. All
approved supplied candidates are explicit selected roots. See
[implementation contract](../../docs/extension-dependencies.md).
