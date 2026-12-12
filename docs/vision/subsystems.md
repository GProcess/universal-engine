# Long-term subsystem directions

**Accepted directions for future design** · Implementation and technology choices open

[ADR 0010](../decisions/0010-long-term-architectural-directions.md) records why the project keeps
dedicated design tracks and common contracts. The [v0.1.0 scope](../releases/v0.1.0.md) defines
what the first usable release needs. The relationships and examples here are illustrative.

## Dedicated design tracks

| Track | Questions and opportunities |
| --- | --- |
| Core Engine | Capability, resource, lifecycle, error, and consistency contracts |
| Communication | Local interfaces, remote protocols, and distributed coordination |
| Security and Trust | Identity, authorization, privacy, integrity, and policy |
| System Integration | Native platform capabilities, devices, and external adapters |
| User Interfaces and Experience | Accessible interfaces and workflows across interaction models |
| Programming and Execution | Language, tooling, program isolation, virtual machines, and emulation |
| Orchestration | Plans, reconciliation, recovery, workflows, and physical safety |
| Artificial Intelligence | Optional assistance, analysis, planning, and controlled autonomy |
| Data and Knowledge | Resource relationships, inventory, provenance, portability, and retention |
| Observability | Diagnostics, metrics, tracing, health, and profiling |
| Distribution and Ecosystem | Artifacts, extension sources, publisher trust, and compatibility |
| Universal Capability Atlas | Prospective domains, constraints, and integration opportunities |

**Illustrative relationships.** Consumers can use shared public engine contracts. Security and
observability cut across those boundaries. The Atlas guides exploration without participating in
runtime dispatch. Arrows express possible relationships among tracks.

```mermaid
flowchart LR
    accTitle: Target relationships among future design tracks
    accDescr: Interfaces, programming tools, and future automation can consume common engine contracts. Security and observability cross those boundaries, and the Atlas informs design.
    interfaces["User interfaces and programming tools"]
    automation["Orchestration and optional AI assistance"]
    contracts["Common public engine contracts"]
    integration["Communication, system integration, and data"]
    trust["Security and trust"]
    observability["Observability"]
    ecosystem["Distribution and ecosystem"]
    atlas["Capability Atlas"]
    interfaces --> contracts
    automation --> contracts
    contracts --> integration
    trust --> contracts
    observability --> integration
    ecosystem --> integration
    atlas -->|Informs design| integration
```

## Programming and execution

Design a general-purpose language that can also use engine capabilities. Support textual and
visual-node representations of the same language and aim for reversible conversion. Consider a
shared semantic model and intermediate representation as the language is designed. Plan native
code and WebAssembly targets according to requirements. Consider virtual bytecode if justified.

Plan a language virtual machine and future hardware or system emulation as distinct design
problems. Combine established tools with project-specific components when justified. Compiler,
assembler, debugger, visual editor, VM, emulator, and related tooling stay independent of the
minimal engine. Compiled programs use common public interfaces and need explicit grants, suitable
isolation, and resource controls. Language grammar, instruction set, compiler framework, execution
runtime, and emulator are open. LLVM, MLIR, and QEMU are illustrative research references.

## Orchestration, resources, and data

Support imperative and declarative operations. Add desired-state reconciliation when needed.
Expose structured, inspectable execution plans. Offer dry-run only where meaningful guarantees
can be documented, including limits on simulation. Use transactions where supported, explicit
compensation where feasible, and checkpoints and resumable workflows where contracts can define
their guarantees. Describe recovery per operation, including irreversible effects.

Add extensible resource relationships and configurable inventory and discovery from authorized
sources. Record data provenance and freshness where relevant. Apply safe writes, versioned
migrations, and recovery according to requirements. Define configurable retention and deletion,
explicit semantic mappings, and validated transformations. Add backup, restore, export, and
migration progressively. Document data portability and apply dedicated handling to secrets.

## Observability and AI

Develop structured, correlatable logs, metrics, traces, events, health information, and profiling
progressively. Support standard formats and adapters. Keep diagnostic export optional and
controlled. Begin with deterministic diagnostics and consider optional AI-assisted diagnostics later.

Keep AI optional. Use it for analysis, assistance, and planning. Validation and authorization stay
deterministic. Configure autonomy and require explicit permissions according to risk. Introduce
versioned declarative operational policies when needed.

## Architectural consistency

- Coordinate conflicting operations with contract-specific preconditions and concurrency control.
  Revalidate relevant preconditions and permissions immediately before applying planned effects.
  A plan has a limited validity determined by its contract and current state.
- Define distributed consistency guarantees per contract and coordinate only where required.
  Distinguish confirmed success, confirmed failure, and indeterminate outcomes. A lost response
  can leave an operation's execution unknown.
- Compose operational and security policies while preserving fundamental security guarantees.
  Provide authorized automation suspension, stopping, and revocation where appropriate. Physical
  systems require domain-specific safety constraints, stated limitations, and suitable stop
  mechanisms. Qualification for safety-critical or regulated deployments requires separate evidence.
- Preserve independent functionality during recoverable component or network failures and report
  degradation explicitly. Introduce revocation, disabling, and quarantine for compromised
  components according to trust policy.
- Separate identities, resources, data, and policies for future multi-user and multi-tenant
  scenarios. Classify data and define privacy and compliance requirements per use case. Use test
  providers, simulations, and fault injection in proportion to risk.

## Cross-cutting design and governance

Define configuration sources and precedence and design safe reload according to contract
guarantees. Specify time, duration, clock, calendar, and timezone semantics where relevant. Make
interfaces and diagnostics progressively localizable while keeping machine contracts stable.
Keep source code and reference documentation in English.

Design UI/UX after the foundation phase, in parallel when the relevant contracts stabilize.
Investigate desktop, web, mobile, CLI, TUI, localization, Generative UI, visual programming editors,
dashboards, and advanced workspaces as separate design topics. Include accessibility in every
interface design. A GUI framework and specific interface implementations remain open.

Adopt transparent governance progressively and review licenses and obligations by component and
integration type. Maintain the [Universal Capability Atlas](capability-atlas.md). Revisit
cross-cutting architecture regularly to identify missing domains, requirements, risks, and
opportunities. Prioritize concrete needs without delaying the first usable engine. Keep a common
roadmap and use focused design sessions for unresolved subsystem questions.
