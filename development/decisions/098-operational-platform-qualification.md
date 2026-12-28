# Task 098 — Integrated Operational Platform Qualification

On 2026-12-28 the maintainer chose **1.1.0** directly for qualification
under [M09-P06](m09-task-plan.md). The numeric CMake version advances
to 1.1.0 with an empty release suffix. This avoids a second transition
from an RC. No tag or publication is authorized. The latest published
stable baseline is [v1.0.0](https://github.com/GProcess/universal-engine/releases/tag/v1.0.0)
at `89a7959a9281b7057fd8601e2a813a7c0ce54ccd`.

## Inputs and compatibility

[097 closed](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8146841688)
at `7647c48b9be3f60ed3196ec7e98ac567f7465149`, tree
`ba67ff472b94c94ac711fd5868b80c587865acd1`. Its executed journeys,
measurements and audit provide a comparison baseline. Its archives
identify version 1.0.0 and cannot serve as 1.1.0 artifacts.

The [comparison with V1](https://github.com/GProcess/universal-engine/compare/89a7959a9281b7057fd8601e2a813a7c0ce54ccd...7647c48b9be3f60ed3196ec7e98ac567f7465149)
has 107 changed paths and no removals. Of 98 installed headers, 94
are byte-identical. ControlPlan.hpp and RecursiveExecution.hpp add
private observation support. NativePublication.hpp and
ProtectedInvocation.hpp change private helpers or friend access.
No declared public signature change was identified. The legacy entry
point, core sources and existing consumer sources are unchanged.
The optional host adds functionality under the [minor version rule](../VERSIONING.md).
Technical contracts, native C ABI, wire and document versions keep
their independent identities. Follow the [SDK migration procedure](../../docs/sdk-integration.md#version-and-abi-stability)
and rebuild consumers. C++ binary layout compatibility is outside
this source guarantee.

## Evidence map

Use the [roadmap criteria](../../docs/roadmap.md#1812-exit-criteria-and-evidence-mapping)
and the checks below for both transition phases. Prior records identify
the design and expected behavior. Only receipts for the exact candidate
can close the corresponding qualification.

| M09 | Evidence to verify | Reference |
| --- | --- | --- |
| E01 | Configure, discover, invoke and compose from installed files without building a custom host. | [Operator guide](../../docs/user-guide.md#optional-operational-host) |
| E02 | Verify independent native and external artifacts, pins and deployment identity. | [096](096-representative-integrations.md) |
| E03 | Check common selection and invocation, unavailable profiles and ambiguity. | [093](093-operational-discovery.md), [094](094-generic-invocation.md) |
| E04 | Load the saved capacity plan, compare outputs and inspect the protected receipt independently. | [095](095-declarative-composition.md), [096](096-representative-integrations.md) |
| E05 | Prove absence of effects under missing authority, altered deployment and disabled receipts. Preserve existing files on refusal. | [092](092-host-assembly.md), [097](097-platform-distribution.md) |
| E06 | Check malformed input, limits, timeout and failure paths, redaction and cleanup. | [094](094-generic-invocation.md), [095](095-declarative-composition.md) |
| E07 | Rebuild V1 consumers, check the CLI, package selectors and exact identity refusals. | [Source contract](../../docs/sdk-integration.md#v1-public-source-contract) |
| E08 | Exercise extracted SDK and library-only packages without host dependencies. | [Distribution profiles](../../docs/distribution-compatibility.md) |
| E09 | Inspect all applicable Windows and Linux builds, optional configurations, assurance and sanitizer jobs. | [Workflow](../WORKFLOW.md#5-existing-coverage-and-transition-safeguards) |
| E10 | Compare paired direct and host paths, allocations, process startup, CPU, peak memory, storage and idle behavior. | [091](091-operational-platform-preflight.md), [097 measurements](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8146841688) |
| E11 | Independently extract actual distributions, run the user journey, check failure isolation, side-by-side installation and rollback. Distinguish hosted execution from byte inspection. | [097](097-platform-distribution.md) |
| E12 | Bind workflow attempts, revisions, tree, stage manifests, consumers, outer and inner digests to each phase. | [Integration policy](../WORKFLOW.md#6-integration-state-machine) |

## Closure rule

Require full PR qualification and an independent audit before protected
integration. Verify the integrated commit and perform full exact-main
qualification with a fresh audit of its own eleven archives. Compare
inventory, metadata, generated package content and source bytes against
independent references. Investigate discrepancies before closure.
Record actual run IDs, measurements, limitations and archive hashes in
the Task 098 PR so recording evidence does not change the qualified tree.
Keep the separate [publication gate](../WORKFLOW.md#61-maintainer-local-official-publication).
