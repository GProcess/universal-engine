# M09 — Operational Software Platform task plan

Maintainer approval: 2026-12-26, explicit M09-P01–P07 in the planning
exchange. The approval authorizes this planning increment and subsequent
approved-scope work under the active workflow; it does not approve any
unresolved detailed architectural contract or publication.

Baseline main: `5b104fd1c58e82e2a4714337573d86c214190fac`, tree `63b658c2b802590410517c767f3ed8d39e6afe2e`.
Official [v1.0.0](https://github.com/GProcess/universal-engine/releases/tag/v1.0.0)
at `89a7959a9281b7057fd8601e2a813a7c0ce54ccd`.
[Publication receipt](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8087128703).
The [strategic review](../../docs/universal-vision.md#83-approved-v1-strategic-review-2026-12-26)
and [complete task breakdown and exit criteria](../../docs/roadmap.md#181-m09---operational-software-platform)
are canonical; this record identifies the approved decisions and boundaries.

| ID | Approved planning decision |
| --- | --- |
| M09-P01 | Operational Software Platform: direct discovery, selection, configuration, composition and execution without a custom C++ host. |
| M09-P02 | Progressive hybrid architecture: initial local on-demand host, permanent daemon deferred until justified. |
| M09-P03 | Tasks 091–098 with their roadmap dependencies, objectives, boundaries, deliverables and planned qualification. |
| M09-P04 | M09-E01–E12, mapped to tasks and evidence; integrated qualification and distinct publication gate. |
| M09-P05 | Preserve independent SDK, minimal core and optional integrations; no unjustified mandatory dependencies. |
| M09-P06 | Target 1.1.0 conditional on compatible public contracts; current identity remains 1.0.0. |
| M09-P07 | Close the V1 strategic review with orientation D (multidirectional, dependency-driven) and initial milestone A (Operational Software Platform). |

## Tradeoffs and limits

A permanent daemon would introduce persistent lifecycle, resource use,
client authentication and service security responsibilities before a
demonstrated need. An on-demand host initially reduces that scope
without requiring a future singleton. Existing V1 CLI behavior and
direct SDK integration remain available. Reuse contribution, trust,
authority, lifecycle, invocation and composition mechanisms instead of
parallel implementations. Trust and valid configuration are not grants.
Selected external processes are not inherently confined.

The initial strategic taxonomy remains open. M06/M07 demonstrate
representative combinations; neither proves arbitrary interoperation.
Other horizons, platforms, domains, products and specialized execution
mechanisms remain prospective. No redesign is justified solely by
missing domain implementations.

## Sequence and qualification

091 establishes evidence, detailed choices and reference budgets; 092
through 094 establish the host, discovery and generic invocation.
095 and independent 096 preparation may overlap after applicable
contracts are approved; combined integration is required before 097.
098 closes the integrated exit criteria. The roadmap contains each
task's prerequisites and evidence mapping. Apply the
[planning gate](../WORKFLOW.md#31-milestone-planning-gate) and
[qualification and integration policy](../WORKFLOW.md#6-integration-state-machine).
The documentation-only planning increment changes no source,
public contract, package membership or version identity.
No fresh native qualification is claimed; applicable evidence is retained
only after successful impact assessment. No official release is authorized.

The [planning gate](https://github.com/GProcess/universal-engine/pull/124#issuecomment-8087568299)
is closed. [Task 091](091-operational-platform-preflight.md) records the
approved OP-091-01–06 and reference evidence. After its qualification
and integration, resume Task 092 — Host Assembly, Configuration and
Authority; detailed decisions remain separate.
