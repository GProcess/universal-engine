# M12 — Universal Development & Toolkit task plan

The maintainer approved all six A options on 2027-01-01, including the
complete Tasks 119–130 and M12-E01–E14 in the
[canonical roadmap](../../docs/roadmap.md#185-m12---universal-development-and-toolkit).
Apply the [planning gate](../WORKFLOW.md#31-milestone-planning-gate).

## Baseline

[Published v1.3.0](https://github.com/GProcess/universal-engine/releases/tag/v1.3.0)
at `308f23c914575cd5c7b2c8182dffab4d6b05d4a4`;
[publication receipt](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8262505110).
[Documentation closure](https://github.com/GProcess/universal-engine/pull/172#issuecomment-8281277627)
at `2815beb0c558769a06c2ef3907bfdd25e74d287d`. Preserve the existing native and distributed
qualification, optional components, English documentation and the
[security strategy](../../docs/universal-vision.md#6-security-and-governance-across-all-horizons).

## Approved decisions

| ID | Approved A boundary |
| --- | --- |
| M12-P01 | Optional modular Universal Development and Universal Toolkit components in the existing repository. Distinct responsibilities; possible later extraction only if justified and approved. Engine does not depend on them. |
| M12-P02 | Hybrid progressive integration: reuse Git, CMake, Ninja and compilers; develop missing abstractions and reusable components rather than wholesale replacement. |
| M12-P03 | C++23, native C ABI and existing interoperability. Deepen the existing SDK and prepare generic boundaries for future languages; no new language-specific SDK commitment. |
| M12-P04 | CLI and programmatic interfaces; scriptable commands and structured contracts. IDE integration remains possible without a specific plugin; GUI and AI remain prospective M13 scope. |
| M12-P05 | Windows and Linux, complete local development, extension and automation journey. No new platform or distributed build orchestration commitment. Existing security guarantees remain mandatory. |
| M12-P06 | Approve Tasks 119–130 and M12-E01–E14. Keep 1.3.0 during development; consider 1.4.0 only for compatible additions after a separate version decision. Publication requires independent explicit approval. |

## Alternatives and tradeoffs

Separate repositories now add coordination, packaging and cross-product
compatibility cost; a single embedded tool would obscure optional product
boundaries. Integration-only limits reusable abstractions; replacing
existing tools prematurely adds maintenance and qualification. Multiple
new language SDKs, IDE/GUI integration, distributed builds and additional
platforms widen the milestone before the local end-to-end path is proven.
The selected options preserve future expansion without making it a
current implementation or publication commitment.

## Execution and qualification boundary

The roadmap records the complete approved task dependencies, scope,
deliverables and exit evidence. Task 119 maps actual reuse and gaps,
compares implementation alternatives, establishes reference measurements
and presents remaining material decisions. Detailed public contracts,
filesystem guarantees, execution admission, tool versions, dependency
choices, SDK and package boundaries remain subject to review. Do not
assume an available isolation facility or a trusted project because an
executable is trusted. Refuse an operation if a required guarantee is
unavailable. No new mandatory engine dependency, automatic tool
installation, remote mutation or release authorization follows.
