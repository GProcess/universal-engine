# M07 — Composition and Recursive Extension task plan

Approved by the maintainer on 2026-12-23, before Task 071 implementation.
Target development version 0.6.0. Official baseline
[v0.5.0](https://github.com/GProcess/universal-engine/releases/tag/v0.5.0)
at fda5ce13b3c262d797fac56f99ef3cb2acbcc460; [M06 closure](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8008011861).

The [canonical roadmap](../../docs/roadmap.md) defines stable Tasks
071–080, deliverables, boundaries, dependencies, execution order and all
ten exit criteria with planned evidence. The maintainer approved the
complete plan and option C: fundamental typed composition. This does not
approve the detailed Task 071 contract representations or limits.

## Architectural orientation

A general-purpose custom programming language adds syntax, parser and
interpreter responsibilities prematurely. A specialized workflow model
risks restricting universal composition. A fundamental typed model
can reuse existing contributions, bindings, semantic values, explicit
authority, execution and lifetime contracts, while leaving future
textual, visual or API interfaces independent.

```mermaid
flowchart TD
    T["Future textual interface"] --> C["Typed composition model"]
    V["Future visual interface"] --> C
    A["Future API or assistant"] --> C
    C --> B["Existing contracts and contribution bindings"]
    B --> E["Execution, authority, ownership and isolation"]
    C --> R["Reusable composed contribution"]
    R --> C
```

Nested composition is bounded and does not issue authority or implicitly
retry effects. Future interfaces are illustrative, not M07 deliverables.

```mermaid
flowchart TD
    C71["071 Contracts"] --> C72["072 Dynamic sequence"]
    C72 --> C73["073 Control"]
    C73 --> C74["074 Reuse"]
    C74 --> C75["075 Extension points"]
    C75 --> C76["076 Loading"]
    C75 --> C77["077 Execution"]
    C75 --> C78["078 Interaction"]
    C75 --> C79["079 Authority"]
    C76 --> C80["080 Integrated qualification"]
    C77 --> C80
    C78 --> C80
    C79 --> C80
```

Extension mechanisms preserve mandatory admission, trust, compatibility,
authority and protection invariants. No new mandatory dependency,
language runtime or general distributed scheduler is approved by this
plan. Mechanism choices, contract details and limits remain separate
collaborative decisions. Next decision: Round 67 — Composition Contracts.
