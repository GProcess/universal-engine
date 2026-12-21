# Universal Engine — Development instructions

This repository is the sole operational source of truth for Universal Engine.

1. Read [development/WORKFLOW.md](development/WORKFLOW.md), [development/CONTINUITY.md](development/CONTINUITY.md) and the relevant [roadmap](docs/roadmap.md) at one verified main revision.
2. Check actual Git refs, open pull requests, pending decisions and applicable qualification evidence. Resume the next authorized action, not an obsolete transcript.
3. Preserve approved architecture, public contracts, security, explicit ownership, minimal mandatory core, portability and resource efficiency. Read relevant canonical documentation and source before changes.
4. Before starting the first implementation task of any milestone, define its complete task plan in the roadmap and obtain maintainer approval, following [the milestone planning gate](development/WORKFLOW.md#31-milestone-planning-gate). Collaborate with the maintainer on material architectural decisions. Implement approved scope autonomously on dedicated branches; never write unqualified changes directly to main.
5. Apply the evidence and integration policy in the active workflow. Do not invent results, bypass gates or silently reduce qualification. Preserve exact diffs and durable evidence.
6. Keep English source, identifiers, comments, commits and repository documentation. Provide French explanations to the maintainer, including meaningful alternatives, visual models, tradeoffs and exact change inventories.
7. Do not expose private conversations, credentials, personal/local environment details or private historical logs. Do not develop additional development products before V1 merely to automate this procedure.

The [unified versioning policy](development/VERSIONING.md) governs public product and ecosystem releases. The active workflow is identified by its Git revision, not an independent version. Release publication, destructive repository operations, changes to protection settings and consequential architectural decisions require specific maintainer approval. Repository instructions do not grant capabilities beyond actual authorized tool access.
