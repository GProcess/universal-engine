# Design history and navigation

The [architecture map](../architecture/overview.md#foundation-design-records) links every
original ADR to its specification. Preserve ADR text, dates and status as historical.
The [backlog](../architecture/overview.md#open-design-questions) identifies outstanding choices.
Keep portable C++23, explicit ownership, modular headless APIs, offline operation and least
privilege as design constraints.

## Foundation Design

The following round numbers retain the original inventory. The ADR column points to related
reasoning, without assigning individual votes to the rounds.

| Round | Subject | Record |
| --- | --- | --- |
| 01 | Functional scope | [0002](../decisions/0002-initial-functional-scope.md) |
| 02, 03, 04 | Capabilities and resources, data and types, errors and diagnostics | [0003](../decisions/0003-core-contracts.md) |
| 05, 05.1 | Lifecycle and supervision | [0004](../decisions/0004-runtime-and-supervision.md) |
| 06, 06.1 | Security and hardening | [0005](../decisions/0005-security-architecture.md) |
| 07 | IPC | [0006](../decisions/0006-local-ipc-and-protocol.md) |
| 08 | Platforms and future programming environment | [0007](../decisions/0007-platform-architecture.md) and [0010](../decisions/0010-long-term-architectural-directions.md) |
| 09 | Performance and technology evolution | [0008](../decisions/0008-performance-and-technology-evolution.md) |
| 10 | Public interfaces and extensions | [0009](../decisions/0009-public-interfaces-and-extensions.md) |
| 11.1, 11.2 | Gap analysis and consistency review | [0010](../decisions/0010-long-term-architectural-directions.md) |
| 11.3 | Implementation and release strategy | [0011](../decisions/0011-first-release-and-implementation-strategy.md) |

## Detailed decisions

| Register | Current authority | Local evidence |
| --- | --- | --- |
| [DD001](DD001.md) | [Errors and results](../architecture/core-contracts.md#portable-c-contract) | [008](../evidence/README.md#task-008) |
| [DD002](DD002.md) | [System Provider](../architecture/system-provider.md#operations-and-fields) | [009](../evidence/README.md#task-009) |
| [DD003](DD003.md) | [Native sources](../architecture/system-provider.md#native-sources-and-bounds) | [010](../evidence/README.md#task-010) |
| [DD004](DD004.md) | [Lifecycle](../architecture/runtime.md#lifecycle-and-ownership) | [011](../evidence/README.md#task-011) |
| [DD005](DD005.md) | [Registry](../architecture/registry.md) | [012](../evidence/README.md#task-012) |
| [DOC001](DOC001.md) | [Documentation standard](DOC001.md) | [012.1](../evidence/local.md) |

The owner-approved registers support the decisions and choice A. Individual vote dates and
verbatim questions are unknown. The first four summaries are dated 12 December 2026. Their original alternatives and individual rationales are unavailable unless explicitly
identified. DD005 retains group context where available. Options considered were not selected
for that checkpoint. Only explicit deferrals establish future intent.

Each entry inherits its register's scope, provenance, dependencies and integration context.
The statements record intent at approval. Implementation links and case notes are retrospective
inspection at PR #8, with DOC001 checked in the local working tree. A named case indicates
where to inspect a particular assertion or example. A suite pass alone cannot verify a policy
or every branch. See the [integration ledger](../evidence/README.md#integration) for exact
revisions, [local reports](../evidence/README.md) for limits and the
[index](../metadata/README.md) for incoming references and refinements.

For example, [DD005-H1](DD005.md#dd005-h1) leads to
[registry_concurrency](../../tests/registry/concurrency.cpp) and [R1](../evidence/README.md#r1).
Look up the suite or R1 to return to the decision.
