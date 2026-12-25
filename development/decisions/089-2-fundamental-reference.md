# Task 089.2 — Fundamental public member reference

Status: candidate increment; qualification pending.

Base d20b77f621eceddbb432624f3ae19ec254e7c537. [M08 plan](m08-task-plan.md) and
[API/ABI reference inventory](089-2-api-abi-reference.md).
[PR 109 candidate qualification](https://github.com/GProcess/universal-engine/pull/109#issuecomment-8067155146)
is complete; its main qualification must finish before this candidate
is opened as the real technical Markdown impact experiment.

Reviewed exact public declarations and, for the two non-inline
functions, the corresponding core implementation:

| Public header | Git blob | Reference reviewed |
| --- | --- | --- |
| ue/Version.hpp | 56f28a62c912f7e051fae059c0926fe4380d81ce | Version aggregate members, defaults and complete numeric query |
| ue/foundation/Error.hpp | 546b9eb0f17a1742dc5477360d396e23e9e164c1 | All enumeration values, construction, standard customization and category lifetime |
| ue/foundation/Result.hpp | 471126fccd1acaa1144d3c4d8881d91edb6aadd2 | Alias identity, active alternative, conditional operations and lifetime |
| ue/abi/Compatibility.hpp | e5115541ce432b62635e6b341ef4fc5492800514 | Every public type, field, named value, function, phase/reason and presence/attempt semantics |

Read src/Version.cpp (9f43a832a946f07139b24f671fd0f272c51b8f34),
src/foundation/Error.cpp (9ee5b358e0ad2c2d894f242a8357723259880868),
and the existing VersionTests, ErrorTests and ResultTests source.
No new execution claim follows from reading them. The generic result
alias delegates standard member signatures and constraints to
std::expected, rather than duplicating the standard library reference.
Historical compiler prose in native-results is explicitly dated.

All fenced blocks, including Mermaid, are byte-identical in the four
modified guides; the two exact SDK selectors remain unique. The
existing package membership, public declarations, build/test scripts
and product version are untouched. Check actual classification on PR
and main and retain prior native evidence only under the qualified new
policy. No new archive or visual rendering claim. Four of 84 public
C++ header families have received this member-level review; the C ABI
entry-point index remains separately covered. Continue the remaining
families in coherent batches. No release authorization.
