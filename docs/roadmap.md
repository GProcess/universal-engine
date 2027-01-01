# Implementation Roadmap

## 1. Purpose

This document establishes the implementation roadmap of
Universal Engine.

It consolidates Task 020 - Implementation Roadmap.

The roadmap translates the approved architecture into progressive
functional increments, implementation milestones and qualification
objectives.

The initial objective was to realize the smallest justified
operational foundation satisfying the approved version 1.0
requirements. Post-V1 milestones extend that foundation through
explicitly approved increments.

The roadmap may evolve according to implementation evidence.

Changes must preserve approved architectural requirements or
explicitly document justified revisions.

## 2. Current Project State

| Property | Value |
| --- | --- |
| Current development version | 1.3.0 |
| Latest published prerelease | [1.0.0-rc.1](https://github.com/GProcess/universal-engine/releases/tag/v1.0.0-rc.1) |
| Latest stable release | [1.3.0](https://github.com/GProcess/universal-engine/releases/tag/v1.3.0) |
| Bootstrap | Completed |
| Fundamental architecture | Completed |
| Architecture documentation | Integrated |
| Native foundation | Completed |
| Dynamic and authorized invocation | Completed |
| Approved architectural decisions | 214 |
| Initial complete qualification targets | Windows and Linux |

Architecture approval does not establish operational completion.

The current implementation provides the qualified native
foundation, including typed results, resource ownership,
native behavior, initial authority enforcement, a standalone
CLI, an installable C++ SDK and distributable artifacts.

M03 introduced native dynamic representations during development
of version 0.2.0.

The initial semantic type and native representation extension
mechanisms are implemented, including explicit associations
and provider-defined content validation.

The initial native compatibility and conversion mechanisms
are implemented, including explicit conversion definitions,
conditional guarantees, restrictive conversion policies
and explicit conversion composition.

Dynamic contracts, contribution resolution and checked native invocation
are implemented. Mediated authority enforcement, controlled issuance,
bounded delegation, restriction, expiry and issuer-controlled revocation
are implemented within the trusted synchronous native boundary.
The M03 foundation has passed local integrated qualification.
See [Dynamic Foundation Qualification](dynamic-foundation-qualification.md).
M04 execution and interaction and M05 trusted native extension integration
are completed. The [v0.4.0 release](https://github.com/GProcess/universal-engine/releases/tag/v0.4.0)
is published at the qualified revision `e984577a6225b0437054d3b372e18eb7e2752d44`.
The [M05 closure and publication receipts](https://github.com/GProcess/universal-engine/pull/52)
record the applicable evidence.
M06 isolation and distributed interaction is completed. The official
[v0.5.0 release](https://github.com/GProcess/universal-engine/releases/tag/v0.5.0)
is published at the qualified revision `fda5ce13b3c262d797fac56f99ef3cb2acbcc460`.
The [M06 qualification and publication receipt](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8008011861)
records all applicable evidence. M07 is qualified and complete. The official
[v0.6.0 release](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0) is published at the qualified revision
`dcd04c23f39d92099d65d033941453fc4ea08e94`.
The [M07 qualification map](composition-recursive-qualification.md),
[qualification receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644) and
[publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481) document the applicable evidence.
M08 completed the V1 roadmap. The official
[v1.0.0 release](https://github.com/GProcess/universal-engine/releases/tag/v1.0.0)
was published on 2026-12-26 at the qualified revision
`89a7959a9281b7057fd8601e2a813a7c0ce54ccd`.

M09 added the optional operational host and the protected capacity
deployment. [v1.1.0](https://github.com/GProcess/universal-engine/releases/tag/v1.1.0)
was published on 2026-12-28 at the qualified revision
`4089695375d695c07913550420748caef8cc89a4`.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148469937)
confirms all 18 files.

M10 added bounded interoperability and two optional Applications archives.
[v1.2.0](https://github.com/GProcess/universal-engine/releases/tag/v1.2.0) was published
on 2026-12-30 at `6e09d5d0479aa3510bc6e4f27f6b97a919a93118`.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8219008778)
verifies eleven archives and eleven SHA-256 sidecars.

M11 added optional persistent and distributed operation.
[v1.3.0](https://github.com/GProcess/universal-engine/releases/tag/v1.3.0) was published
on 2026-12-31 at `308f23c914575cd5c7b2c8182dffab4d6b05d4a4`.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8262505110)
verifies eleven archives and eleven SHA-256 sidecars.

## 3. Milestone Overview

| ID | Milestone | Target version | Status |
| --- | --- | --- | --- |
| M00 | Bootstrap | 0.0.1 | Completed |
| M01 | Fundamental Architecture | 0.0.1 | Completed |
| M02 | Native Foundation | 0.1.0 | Completed |
| M03 | Dynamic and Authorized Invocation | 0.2.0 | Completed |
| M04 | Execution and Interaction | 0.3.0 | Completed |
| M05 | Native Extension and Integration | 0.4.0 | Completed |
| M06 | Isolation and Distributed Interaction | 0.5.0 | Completed |
| M07 | Composition and Recursive Extension | 0.6.0 | Completed |
| M08 | Universal Foundation Qualification | 1.0.0 | Completed |
| M09 | Operational Software Platform | 1.1.0 | Completed |
| M10 | Integration & Interoperability | 1.2.0 | Completed |
| M11 | Persistent & Distributed Operation | 1.3.0 | Completed |
| M12 | Universal Development & Toolkit | To be decided | Approved plan |

```mermaid
flowchart TD
    M00["M00 - Bootstrap"]
    M01["M01 - Fundamental Architecture"]
    M02["M02 - Native Foundation - 0.1.0"]
    M03["M03 - Dynamic and Authorized Invocation - 0.2.0"]
    M04["M04 - Execution and Interaction - 0.3.0"]
    M05["M05 - Native Extension and Integration - 0.4.0"]
    M06["M06 - Isolation and Distributed Interaction - 0.5.0"]
    M07["M07 - Composition and Recursive Extension - 0.6.0"]
    M08["M08 - Universal Foundation Qualification - 1.0.0"]
    M09["M09 - Operational Software Platform - 1.1.0"]
    M10["M10 - Integration and Interoperability"]
    M11["M11 - Persistent and Distributed Operation"]
    M12["M12 - Universal Development and Toolkit"]

    M00 --> M01
    M01 --> M02
    M02 --> M03
    M03 --> M04
    M04 --> M05
    M05 --> M06
    M06 --> M07
    M07 --> M08
    M08 --> M09
    M09 --> M10
    M10 --> M11
    M11 --> M12
```

Target versions establish intended functional progression.

Additional intermediate releases may be introduced when justified.

Milestones do not establish fixed delivery dates.

## 4. Completed and Initial Milestones

### 4.1. M00 - Bootstrap

The bootstrap milestone establishes the initial development
foundation.

| Task | Subject | Status |
| --- | --- | --- |
| 001 | Legacy Repository Preflight | Completed |
| 002 | Legacy Repository Archiving | Completed |
| 003 | New Repository Creation | Completed |
| 004 | Toolchain Qualification | Completed |
| 005 | Project Foundations | Completed |
| 006 | Coding Standards | Completed |
| 007 | Build System | Completed |
| 008 | First C++ Implementation | Completed |
| 009 | Testing and CI | Completed |
| 010 | Bootstrap Qualification | Completed |

Qualification evidence is maintained in the bootstrap qualification
document.

### 4.2. M01 - Fundamental Architecture

| Task | Subject | Status |
| --- | --- | --- |
| 011 | Universal Coverage Analysis | Completed |
| 012 | Conceptual Model | Completed |
| 013 | Primitive Reduction | Completed |
| 014 | Fundamental Contracts | Completed |
| 015 | Extension Architecture | Completed |
| 016 | Security Architecture | Completed |
| 017 | Execution Architecture | Completed |
| 018 | Architecture Synthesis | Completed |
| 019 | Architecture Validation | Completed |
| 020 | Implementation Roadmap | Completed |

The milestone becomes completed when its remaining documentation
is integrated and verified.

## 5. M02 - Native Foundation

### 5.1. Objective

Target version: `0.1.0`.

Establish the first usable native implementation and standalone
application.

The milestone must demonstrate actual behavior rather than
accumulate unused foundational abstractions.

### 5.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| Foundation | Necessary error, result and identity semantics |
| Native contracts | Typed contracts and behavior |
| Resources | Ownership, borrowing and validity |
| Invocation | Direct compatible native execution |
| Authority | Effective protection for initially managed effects |
| Host integration | Integration from an external C++ application |
| Standalone application | Initial executable |
| CLI | Access to representative functionality |
| Distribution | Initial SDK and usable artifacts |
| Qualification | Tests, documentation and initial measurements |

The milestone should investigate the feasibility of future
Windows and Linux isolation mechanisms sufficiently early.

No untrusted execution is permitted without required effective
protection.

### 5.3. Planned Tasks

| Task | Subject | Status |
| --- | --- | --- |
| 021 | Foundation Implementation Preflight | Completed |
| 022 | Fundamental Error Semantics | Completed |
| 023 | Typed Results and Native Contracts | Completed |
| 024 | Native Resource and Lifetime Semantics | Completed |
| 025 | Native Behavior and Invocation | Completed |
| 026 | Initial Authority and Protected Access | Completed |
| 027 | First Standalone Application | Completed |
| 028 | Initial CLI | Completed |
| 029 | SDK and Distribution Foundation | Completed |
| 030 | Native Foundation Qualification | Completed |

The planned task boundaries may be refined or merged when
justified by actual implementation requirements.

### 5.4. Exit Criteria

- A compatible external C++ application can use the engine.
- Representative native behavior is operational.
- Applicable ownership and lifetime guarantees are demonstrated.
- Initially exposed protected effects are effectively controlled.
- The standalone executable and CLI are usable.
- Initial distributable artifacts are available.
- Relevant tests and documentation are complete.
- Initial performance references are established.

## 6. M03 - Dynamic and Authorized Invocation

### 6.1. Objective

Target version: `0.2.0`.

Enable dynamic discovery, selection and invocation of compatible
contributions with effective authority enforcement.

### 6.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| Dynamic representation | Runtime-described information |
| Type extension | Custom types and representations |
| Conversion | Explicit compatible transformation |
| Contract description | Dynamic and extensible contracts |
| Contributions | Registration and discovery |
| Resolution | Explicit and automatic selection |
| Binding | Compatible implementation association |
| Invocation | Dynamic behavior execution |
| Authority | Authorization, restriction, delegation and revocation |
| Qualification | Interoperability and invalid interaction rejection |

### 6.3. Implementation Tasks

| Task | Responsibility | Status |
| --- | --- | --- |
| 031 | Dynamic Information and Representation | Completed |
| 032 | Custom Types and Representation Extension | Completed |
| 033 | Conversion and Compatibility | Completed |
| 034 | Dynamic Contracts | Completed |
| 035 | Contribution Registration and Discovery | Completed |
| 036 | Resolution and Binding | Completed |
| 037 | Dynamic Invocation | Completed |
| 038 | Authority Enforcement | Completed |
| 039 | Delegation, Restriction and Revocation | Completed |
| 040 | Dynamic Foundation Qualification | Completed |

### 6.4. Exit Criteria

- Dynamic information can participate in compatible interactions.
- A custom representation is operational.
- Compatible contributions can be registered and discovered.
- Multiple implementations may satisfy the same contract.
- Explicit and automatic resolution are demonstrated.
- Dynamic invocation preserves applicable contract guarantees.
- Protected effects require valid authority.
- Delegation does not implicitly increase authority.
- Applicable revocation guarantees are enforced.
- Incompatible contracts and invalid contributions are rejected.

## 7. M04 - Execution and Interaction

### 7.1. Objective

Target version: `0.3.0`.

Establish representative asynchronous execution and interaction
mechanisms without imposing their costs on direct native paths.

### 7.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| Lifecycle | Execution states and transitions |
| Context | Adapted information and authority propagation |
| Completion | Asynchronous outcomes |
| Cancellation | Request, acknowledgement and termination semantics |
| Time | Applicable deadlines and waiting limits |
| Concurrency | Explicit synchronization guarantees |
| Messages | Information exchange |
| Events | Occurrence notification |
| Streams | Progressive interaction |
| Flow control | Bounded consumption and saturation strategies |
| Failure semantics | Partial and indeterminate results |
| Qualification | Concurrency, lifetime and resource behavior |

### 7.3. Implementation Tasks

| Task | Responsibility | Status |
| --- | --- | --- |
| 041 | Execution Lifecycle | Completed |
| 042 | Execution Context | Completed |
| 043 | Asynchronous Completion | Completed |
| 044 | Cancellation and Temporal Semantics | Completed |
| 045 | Concurrent Execution | Completed |
| 046 | Messages | Completed |
| 047 | Events | Completed |
| 048 | Streams | Completed |
| 049 | Flow Control and Failure Semantics | Completed |
| 050 | Execution and Interaction Qualification | Completed |

### 7.4. Exit Criteria

- Synchronous and asynchronous execution are demonstrated.
- Completion and lifetime guarantees are preserved.
- Cancellation requests remain distinct from actual termination.
- Expired waits do not imply absence of effects.
- Representative messages, events and streams are operational.
- Continuous interaction does not require complete materialization.
- Required resource limits and saturation strategies are enforced.
- Relevant concurrency and failure tests succeed.

See [Execution and Interaction Qualification](execution-interaction-qualification.md)
for the integrated scenario matrix and applicable limits.

## 8. M05 - Native Extension and Integration

### 8.1. Objective

Target version: `0.4.0`.

Enable independently developed native extensions through a
versioned C ABI.

### 8.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| C ABI | Initial versioned binary interface |
| Compatibility | Validation and negotiation |
| Loading | Native Windows and Linux integration |
| Trust | Evaluation before potential code execution |
| Metadata | Extension and contribution descriptions |
| Dependencies | Required and optional prerequisites |
| Activation | Controlled initialization |
| Publication | Coherent operational availability |
| Lifetime | Active references and callbacks |
| Replacement | Representative controlled substitution |
| Removal | Safe unloading or refusal |
| Qualification | Binary interoperability and failure handling |

### 8.3. Implementation Tasks

Approved by the maintainer on 2026-12-21. The complete plan is
recorded before Task 051 implementation. Task-specific public contracts
and security decisions retain their separate approval gates.

| Task | Responsibility | Expected deliverable and scope | Prerequisites | Status |
| --- | --- | --- | --- | --- |
| 051 | Native C ABI Foundation | Minimal public C-compatible binary contract and independently compiled producer/consumer; no native loader | M04 | Completed |
| 052 | ABI Compatibility and Negotiation | Explicit version, structure and interface compatibility validation and negotiation | 051 | Completed |
| 053 | Extension Discovery, Metadata and Trust | Metadata discovery without executing the extension, trust evaluation before loading, refusal without required protection | 051–052 | Completed |
| 054 | Extension Dependencies | Deterministic required/optional dependency resolution and rejection of incompatible prerequisites | 052–053 | Completed |
| 055 | Native Extension Loading | Controlled Windows and Linux native loading subject to trust and dependency prerequisites | 051–054 | Completed |
| 056 | Extension Activation | Controlled initialization, failure cleanup and activation state | 054–055 | Completed |
| 057 | Contribution Publication and Invocation | Coherent operational publication and invocation using existing dynamic contracts and authority mechanisms | 056, M03 | Completed |
| 058 | Extension Lifetime and Removal | Active reference and callback lifetime protection, quiescence and safe unloading or refusal | 055–057 | Completed |
| 059 | Controlled Extension Replacement | Representative substitution preserving applicable lifetime and operational invariants | 058 | Completed |
| 060 | Native Extension and Integration Qualification | Integrated qualification of all M05 exit criteria and development candidate 0.4.0; official release remains separate | 051–059 | Completed |

Execute in task order. Independent documentation and test preparation
may be grouped where dependencies permit; trust precedes native
loading, and lifetime protection precedes replacement. No mandatory
hostile-code confinement or distributed transport is introduced by
M05; refuse untrusted native execution without effective protection.

| Exit criterion | Planned qualification evidence |
| --- | --- |
| Independent native extensions | 051, 052, 055, 060: independently compiled producers/consumers and native loading |
| Documented versioned C ABI | 051, 052, 060: C/C++ compilation, layout, version and negotiation tests |
| Explicit ownership and release | 051, 058, 060: boundary ownership, active reference and release tests |
| Trust before execution | 053, 055, 060: discovery without execution and refusal before loading |
| Invalid dependencies and incompatible interfaces rejected | 052, 054, 060: negative compatibility and dependency tests |
| No partial operational publication | 056, 057, 060: initialization failure and publication consistency |
| Representative replacement | 059, 060: substitution and invariant preservation |
| Unsafe unloading prevented | 058, 060: active references, callbacks and refusal |
| No untrusted execution without effective confinement | 053, 055, 060: negative trust/protection cases |

The approved plan and Round 47 scope are recorded in
`development/decisions/m05-task-plan.md` and
`development/decisions/051-native-c-abi-foundation.md`.
Material plan changes require maintainer approval.

The [M05 integrated qualification](native-extension-integration-qualification.md)
maps each exit criterion to the relevant contracts, representative interactions
and recorded evidence. Task 060 qualification and official publication remain
distinct gates.

### 8.4. Exit Criteria

- Independently built native extensions can be integrated.
- The applicable C ABI is documented and versioned.
- Ownership and release responsibilities are explicit.
- Required trust is established before native code execution.
- Invalid dependencies and incompatible interfaces are rejected.
- Activation does not expose partially initialized behavior as
  operational.
- Representative replacement is demonstrated.
- Unsafe unloading is prevented.
- Untrusted native code is not executed without effective
  confinement.

## 9. M06 - Isolation and Distributed Interaction

### 9.1. Objective

Target version: `0.5.0`.

Establish effective untrusted integration, local communication
and representative distributed cooperation.

### 9.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| External processes | Independent program integration |
| Local transport | Interprocess communication |
| Boundary representation | Explicit information transfer |
| Isolation contracts | Applicable protection guarantees |
| Windows backend | Effective supported confinement |
| Linux backend | Effective supported confinement |
| Resource limits | Enforced representative restrictions |
| Resource access | Controlled external interactions |
| Multi-instance operation | Independent instance cooperation |
| Remote integration | Representative remote communication |
| Failure containment | Interruption and component failure handling |
| Qualification | Positive, negative and adversarial tests |

### 9.3. Implementation Tasks

Approved by the maintainer on 2026-12-22, before Task 061 implementation.
The complete milestone plan is recorded in
[development/decisions/m06-task-plan.md (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/m06-task-plan.md).
Task-specific public contracts, mechanisms and security decisions retain
their separate approval gates.

| Task | Responsibility | Expected deliverable and scope | Prerequisites | Status |
| --- | --- | --- | --- | --- |
| 061 | External Process Foundation | Windows/Linux trusted external process creation, supervision, observation and explicit lifetime; no untrusted execution | M04, M05 | Qualified |
| 062 | Boundary Representation and Local Transport | Versioned portable information representation, validated bounded framing and local IPC; no native pointer transfer | 061, M03, M04 | Qualified |
| 063 | External Process Integration | Representative trusted external contribution discovery, negotiation, invocation, authority and interruption semantics | 061–062 | Qualified |
| 064 | Isolation Contracts and Admission | Explicit required protection profiles, restrictive policies, applicable guarantees and refusal if protection cannot be established | 061–063 | Qualified |
| 065 | Windows Isolation Backend | Effective supported confinement established before untrusted execution, with applicable access restrictions and resource limits | 064 | Qualified |
| 066 | Linux Isolation Backend | Effective supported confinement established before untrusted execution, with applicable access restrictions and resource limits; refusal on insufficient environments | 064 | Qualified |
| 067 | Resource Control and Failure Containment | Controlled resource access, mediated authorized effects, enforced consumption limits and representative failure containment | 063–066 | Qualified |
| 068 | Local Multi-Instance Interaction | Authenticated independent instance identity, discovery and compatible local cooperation without mandatory central coordination | 062–063, 067 | Qualified |
| 069 | Remote Distributed Interaction | Representative authenticated and protected remote transport, local authority, interruption and indeterminate outcomes | 068, M04 | Qualified |
| 070 | Isolation and Distributed Interaction Qualification | Integrated positive, negative and controlled adversarial qualification, resource/performance evidence, distribution and development candidate 0.5.0 | 061–069 | Qualified |

Execute in task order. Windows and Linux backends share approved
contracts but are independently qualified; documentation and test
preparation may proceed in parallel where justified. Tasks 061–063
are restricted to trusted external processes. Untrusted execution
requires established and qualified effective protections, not merely
process separation or logical authorization. No automatic fallback to
weaker protections. The initial distributed profile preserves instance
autonomy and local resource-owner authority, with optional coordination.
No implicit retry of an effect whose outcome is indeterminate.
The mandatory portable core and existing qualified contracts remain
preserved. Mechanism choices are deferred to their task decisions.

| Exit criterion | Planned qualification evidence |
| --- | --- |
| External process participates in compatible interactions | 061–063: independent producer and actual compatible invocation |
| Confinement established before untrusted execution | 064–067: pre-execution protection evidence and refusal |
| Prohibited resource access effectively prevented | 065–067: controlled negative resource-access tests |
| Required resource limits enforced | 065–067: controlled limit exceedance and observed enforcement |
| Refusal if necessary protections unavailable | 064–067: insufficient environment and policy refusal |
| Independent cooperation without mandatory central coordination | 068: two autonomous instances |
| Representative remote communication operational | 069: authenticated remote peer interaction |
| Interruption preserves uncertainty semantics | 063, 068–070: interruption at relevant invocation boundaries |
| Applicable failure containment demonstrated | 061, 067–070: process exit, failure, disconnect and controlled recovery |

Task 070 consolidates all nine criteria and the applicable full
qualification matrix in the [M06 integrated qualification](isolation-distributed-qualification.md).
The [Task 070 qualification receipt](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8006048655)
and [official publication receipt](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8008011861)
close the milestone within the approved profiles. Official publication is a separate gate.
General distributed orchestration, consensus and storage, proprietary
hypervisors or container systems, automatic process migration,
programmable composition (M07) and universal all-platform confinement
are not required by M06. These scope boundaries do not limit the
long-term Universal Engine architecture.

### 9.4. Exit Criteria

- An external process can participate in compatible interactions.
- Required confinement is established before untrusted execution.
- Representative prohibited resource access is effectively prevented.
- Required resource limits are enforced.
- Integrations are refused when necessary protections are unavailable.
- Independent instances can cooperate without mandatory central
  coordination.
- Representative remote communication is operational.
- Communication interruption preserves uncertainty semantics.
- Applicable failure containment guarantees are demonstrated.

## 10. M07 - Composition and Recursive Extension

### 10.1. Objective

Target version: `0.6.0`.

Complete the initial realization of programmable composition and
recursive extension of fundamental mechanisms.

### 10.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| Composition contracts | Compatible composed behavior |
| Data composition | Information transfer between operations |
| Control flow | Sequence, conditions and repetition |
| Dynamic composition | Runtime construction |
| Failure handling | Outcomes and effects |
| Recursive composition | Reusable composed operations |
| Extension points | Custom contribution contracts |
| Loading extension | Extension-provided additional loader |
| Execution extension | Additional execution mechanism |
| Interaction extension | Additional interaction mechanism |
| Authority extension | Compatible specialized protection mechanism |
| Qualification | Recursive and cross-mechanism interoperability |

### 10.3. Implementation Tasks

Approved on 2026-12-23. See the [complete M07 decision (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/m07-task-plan.md).
The approved orientation is fundamental typed composition independent of
any particular textual language, visual editor or workflow UI. Preserve
existing contracts, explicit effects and authority, lifetime and isolation.

| Task | Responsibility | Expected deliverable and scope | Prerequisites | Status |
| --- | --- | --- | --- | --- |
| 071 | Composition Contracts | Versioned typed operation and port references, explicit binding and validation rules, data/effect/authority/lifetime requirements; no general-purpose language | M03–M06 | Qualified |
| 072 | Dynamic Data and Sequence Composition | Bounded runtime construction, compatible operation resolution and representative ordered execution with explicit data ownership | 071 | Qualified |
| 073 | Conditional Control and Repetition | Typed predicates, explicit branches and bounded repetition; cancellation, deadlines and uncertain outcomes | 071–072, M04 | Qualified |
| 074 | Reusable Recursive Composition | Publish a validated composition as a compatible contribution, nest under explicit limits and preserve scope/effects | 071–073 | Qualified |
| 075 | Custom Extension Points | Versioned typed extension-point contract, registration/discovery/resolution, lifecycle and authority constraints | 071–074, M05 | Qualified |
| 076 | Extension-provided Loading Mechanism | Trusted loader extension admits a further compatible independent extension through the same trust/isolation/lifecycle gates | 075, M05–M06 | Qualified |
| 077 | Extension-provided Execution Mechanism | Representative alternate executor behind compatible admission, task/outcome/cancellation/resource contracts | 075, M04, M06 | Qualified |
| 078 | Extension-provided Interaction Mechanism | Representative alternate interaction adapter with explicit boundary and failure semantics | 075, M04, M06 | Qualified |
| 079 | Extension-provided Authority Mechanism | Representative restrictive authority adapter preserving resource-owner authority, effect-time checks and deny-by-default | 075, M03, M06 | Qualified |
| 080 | Integrated M07 Qualification | Continuous recursive composition and extension-of-extension scenarios, adversarial invariants, phase-specific benchmarks, distributions and development candidate 0.6.0 | 071–079 | Qualified |

Execute 071–080 in order. Independent adapter design/test preparation may
proceed after the Task 075 decisions are approved; actual implementation
remains subject to task-specific material decisions and qualification.
No mandatory new language, plugin runtime, global scheduler or registry,
implicit authority transfer, native untrusted execution, unbounded recursion
or retry of indeterminate effects is required.

| Exit criterion | Planned qualification evidence |
| --- | --- |
| Dynamic compatible invocation | 071–072: typed construction and actual invocation |
| Conditional control and repetition | 073: branch and bounded repetition controls |
| Data, authority and lifetime guarantees | 071–074, 080: negative compatibility, ownership and permission controls |
| Reusable composed behavior | 074: independently invocable composed contribution |
| Custom extension point | 075: compatible registration/discovery and rejection |
| Extension-provided additional loader | 076: trusted compatible loading mechanism |
| Further extension through the loader | 076: independently admitted extension with actual invocation |
| Additional execution mechanism | 077: compatible alternate execution and failure controls |
| Additional interaction and authority mechanisms | 078–079: alternate adapters within mandatory guarantees |
| Recursive mandatory protection invariants | 074–080: nested limits, refusal and integrated adversarial controls |

Task 080 consolidates all ten criteria and the applicable full
qualification matrix in the [M07 qualification map](composition-recursive-qualification.md).
The [qualification receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644) and
[official publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481) close M07 within its approved scope.

### 10.4. Exit Criteria

- Dynamic composition can invoke compatible operations.
- Conditional control and repetition are demonstrated.
- Composition preserves applicable data, authority and lifetime
  guarantees.
- A composition can become a reusable behavior.
- A custom extension point is operational.
- An extension can introduce an additional loading mechanism.
- A further extension can be introduced through that mechanism.
- An additional execution mechanism is operational.
- Additional interaction and authority mechanisms are demonstrated
  within applicable guarantees.
- Recursive extension preserves mandatory protection invariants.

The milestone should establish initial operational coverage of
all major fundamental responsibilities.

Remaining deficiencies must be resolved before version 1.0.

## 11. M08 - Universal Foundation Qualification

### 11.1. Objective

Target versions:

- `1.0.0-rc.1` and subsequent release candidates when required.
- `1.0.0` following successful qualification.

Establish complete operational qualification of the indispensable
fundamental responsibilities.

### 11.2. Implementation Scope

| Area | Expected responsibility |
| --- | --- |
| Coverage audit | Traceability of all indispensable obligations |
| Architecture audit | Dependency and complexity review |
| Security qualification | Adversarial tests and appropriate review |
| Portability | Complete initial Windows and Linux qualification |
| Performance | Reproducible resource and latency measurements |
| Codebase consolidation | Evidence-led code, file, build, test and script quality and maintainability |
| API stabilization | Documented public contracts and independently usable SDK |
| ABI stabilization | Versioned binary compatibility |
| Distribution | Libraries, SDK, executable and standard implementations |
| Supply chain | Integrity, dependency inventory and provenance |
| Documentation and developer experience | Restructured English product documentation, complete SDK/API/ABI references, tested examples and independent onboarding |
| Release candidates | Integrated qualification |
| Final qualification | Conditional version 1.0 publication |

### 11.3. Implementation Tasks

Approved by the maintainer on 2026-12-24. See the
[complete M08 decision (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/m08-task-plan.md).
The approved approach is evidence-first qualification and targeted gap
closure, not routine repetition of all previous checks or speculative
redesign. The maintainer [approved the V1 quality amendment](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035435346) on
2026-12-24, after the initial plan and before Task 086. See the
[amended plan and mandatory sub-gates (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/m08-task-plan.md#approved-v1-quality-amendment).
Stable task identifiers and the initial architectural obligations remain.

| Task | Responsibility | Objective and scope | Expected deliverable and qualification evidence | Prerequisites | Status |
| --- | --- | --- | --- | --- | --- |
| 081 | Operational Coverage and Gap Audit | Map 10 fundamental responsibilities, all 40 operational inventory rows, all Q-01–30, and AR-01–10 to actual code, tests, receipts, conditions; distinguish stale roadmap statuses from gaps. No speculative mechanisms. | Complete traceability ledger with evidence identity, applicability, severity, owner task and closure criteria; missing mandatory coverage becomes blocking. | M07 closure and M08 approved plan | Qualified and closed |
| 082 | Architecture, Minimality and Dependency Audit | Inspect module and public include/link dependencies, bootstrap, ownership, direct paths, optional separation and existing core autonomy. Correct only justified structural gaps. | Dependency map, architecture risk disposition, minimal/complete and library-only checks; review exact affected source/test evidence. | 081 | Qualified and closed |
| 083 | Security, Privacy and Failure Containment Qualification | Threat model, authorization/effect-time/revocation, trust, loader/lifetime/replacement, malformed boundaries, Windows/Linux isolation, resource limits, refusal and Q-28; inspect actual prohibited effects, confidentiality and no telemetry. | Adversarial positive/negative tests, static analysis/sanitizer/fuzzing where appropriate, finding dispositions, explicit trust/profile limitations; mandatory findings closed, not waived. | 081; 082 boundary inventory; independent security test design can proceed | Qualified |
| 084 | Windows and Linux Complete Platform Qualification | Map applicable native/remote, isolated and optional profiles to MSVC/GCC/Clang, supported environments, fail-closed unsupported cases and independent SDK; no unsupported blanket platform claims. | Platform support/guarantee matrix and exact configuration evidence, actual OS behavior and failure/refusal observations; smallest indispensable local handoff only. | 081–083 | Qualified |
| 085 | Resource and Performance Qualification | Inventory native/dynamic, memory/startup/idle CPU, allocations, transport, storage, concurrency and isolation workloads; use existing paired methodology; derive evidence-backed budgets where justified, investigate regressions. | Reproducible measurement protocol and baseline, actual samples, reference workloads, regression disposition; controlled measurements when indispensable, no universal timing promise. | 081–084; benchmark design may proceed independently | Qualified |
| 086 | Codebase, Public API and Contract Stabilization | Whole-repository quality and debt audit; justified refactoring of C++ code, names, files, public/private headers, CMake, tests, benchmarks, scripts and repository layout before API freeze. Inventory installed interfaces and CMake targets; review semantics, errors, ownership, lifetime, concurrency and extension points; resolve justified incompatible pre-1.0 gaps; distinguish stable/experimental. Strengthen static analysis, coverage, targeted fuzzing, lifecycle and concurrency tests and standalone header compilation. | Pinned inventory and findings ledger, evidence-based refactoring diffs, applicable regression and resource/security evidence, quality and coverage dispositions, independent installed consumers, stable contract inventory and source compatibility policy. No unnecessary rewrite, arbitrary coverage quota or new mandatory dependency. Sub-gates 086.1–086.5. | 081–085; approved quality amendment integrated | Qualified |
| 087 | ABI and Boundary Compatibility Stabilization | Review versioned C ABI, negotiation, layout, calling conventions, ownership/lifetime, independent native module fixtures, protocol/schema identities, compatibility and refusal. Establish evolution/deprecation and migration rules in conjunction with stable API; no universal cross-toolchain C++ ABI. | Versioned API/ABI compatibility envelope and evolution policy, executable independent producer/consumer matrix, malformed/unsupported versions refused; sub-gates 087.1–087.3. | 086 | Qualified |
| 088 | Distribution, Supply Chain and Provenance Qualification | Review final Runtime/SDK/Complete and library-only inventories, optional dependencies, installation in clean independent Windows/Linux environments, integrity, exact dependency inventory/SBOM, licensing, vulnerabilities and reporting policy, provenance, reproducible process and controlled binary comparison as justified. | Release-ready manifests, dependency/license/SBOM and vulnerability dispositions, reporting channel, actual clean installation/consumption and independent package audits, reproducible build observations and limits; sub-gates 088.1–088.4. Recheck final documentation distribution membership in 089/090. | 082–087 | Qualified and closed |
| 089 | Documentation, Developer Experience and Integrated Release Candidate | Refactor all product documentation around reader needs, preserve historical decisions/evidence, build complete SDK quickstart, tutorials, API/ABI reference, extension, security, architecture, deployment, performance, contribution, compatibility/migration and troubleshooting guides; test examples and independently use extracted SDK from documentation alone. Define approved prerelease identity and construct 1.0.0-rc.1 only after prior gates and documentation quality gate. | Canonical English navigable documentation and diagrams, complete stable API/ABI coverage, executable examples and independent developer journey, documentation/SDK distribution inventory and actual links/examples checks, release notes/changelog, integrated Q-01–30 and additional scenarios, exact full RC qualification/audits and receipt. Sub-gates 089.1–089.5; RC publication separately authorized. | 081–088 | Qualified and closed. RC published |
| 090 | Final 1.0 Qualification and Publication Gate | Fresh cross-cutting review of implementation, tests, docs, SDK, distribution, security, resources and all remaining findings against every V1 criterion. Resolve RC findings and qualify exact final 1.0.0 transition; further RCs if justified; no schedule-based release. | Signed-off traceability and quality closure ledger, no unresolved blocking defect, full exact-final remote matrix and independent original archive audit, explicit maintainer publication decision and verified tag/asset receipt. Sub-gates 090.1–090.4. | 089 and all mandatory findings resolved | Qualified, published and closed |

Execute 081–090 in order. Independent inventory, security test and
benchmark preparation may proceed after applicable scope approval.
No compatibility freeze or candidate bypasses dependencies. Mandatory
gaps must be resolved in the assigned tasks or an explicitly approved
plan amendment. Final exact-release qualification is mandatory.

| Exit criterion | Planned qualification evidence |
| --- | --- |
| Every indispensable obligation | 081, 089, 090: traceability and closure ledger |
| All applicable scenarios | 081, 089, 090: acceptance and integrated Q-01–30 plus additional mandatory scenarios |
| Windows and Linux | 084, 089, 090: platform matrix and final qualification |
| Effective supported confinement | 083, 084, 089: actual prohibited-effect controls |
| Refusal of unavailable protections | 083, 084, 089: fail-closed controls |
| API and ABI stabilization | 086, 087: stable contracts and independent consumers |
| Resource consumption and performance | 085: reference workloads and justified budgets |
| Reproducible, validated distributions | 088, 089, 090: provenance and independent archive audit |
| Security and dependency findings | 083, 088, 090: disposition and mandatory closure |
| Actual limitations | 081–089: explicit applicability and documented boundaries |
| Release qualification | 089, 090: exact candidates and final release gates |
| Code quality and repository maintainability | 086, 090: full inventory, findings, justified refactoring and cross-cutting review |
| Test and analysis sufficiency | 086, 089, 090: critical-path coverage, static analysis, malformed-input and prolonged resource/concurrency controls |
| Professional SDK and documentation | 086–089, 090: stable inventory, complete references, tested examples and independent clean consumer journey |
| Compatibility and lifecycle | 086, 087, 089: stable/experimental classification, evolution/deprecation and migration |
| Clean installation and security reporting | 088, 089, 090: independent install, release inventory and vulnerability policy |

The [Task 081 coverage and gap ledger (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/081-operational-coverage-audit.md)
records all 10 fundamental responsibilities, 40 operational obligations,
30 scenarios and 10 architecture risks. Tasks 082–089 closed G01–G09
within their qualified scopes. Task 090 closed G10 with the candidate
review, exact final qualification and verified stable publication.
[Task 081 closure](https://github.com/GProcess/universal-engine/pull/79#issuecomment-8032766985)
confirms the original inventory.
[Task 082 architecture audit (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/082-architecture-minimality-audit.md)
records G01 structural closure, dependency evidence and the security
boundary inventory. See the [Task 082 closure](https://github.com/GProcess/universal-engine/pull/80#issuecomment-8033232850).
[Task 083 security qualification (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/083-security-privacy-qualification.md)
records the threat model, targeted adversarial controls and Q-28
privacy evidence; [Task 083 closure](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034295380)
closes G02/G03 in the representative scope.
[Task 084 platform qualification (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/084-platform-qualification.md)
records all 40 obligations across the tested Windows/Linux toolchains,
actual native profile/refusal evidence and environmental limits. G04
closed by the [Task 084 receipt](https://github.com/GProcess/universal-engine/pull/82#issuecomment-8034536304).
[Task 085 performance qualification (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/085-resource-performance-qualification.md)
records the actual reference observations and new benchmark coverage;
G05 and representative Q-30 closed by the [Task 085 receipt](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035539190).
The [quality amendment integration](https://github.com/GProcess/universal-engine/pull/84#issuecomment-8035705122) is qualified.
[Task 086.1 codebase and repository audit (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/086-1-codebase-repository-audit.md)
records all tracked groups and the F001–F014 findings before refactoring.
[086.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/85#issuecomment-8036416023).
[Task 086.2 code and file refactoring (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/086-2-code-file-refactoring.md)
records narrow F002/F003 extractions, targeted checks and paired
observations. [086.2 qualified and closed](https://github.com/GProcess/universal-engine/pull/86#issuecomment-8037899386).
[Task 086.3 build and tooling refactoring (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/086-3-build-tooling-refactoring.md)
is [qualified and closed](https://github.com/GProcess/universal-engine/pull/87#issuecomment-8040099484).
[Task 086.4 quality and regression assurance (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/086-4-quality-regression-assurance.md)
is [qualified and closed](https://github.com/GProcess/universal-engine/pull/88#issuecomment-8044670011).
[Task 086.5 API and public contract stabilization (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/086-5-api-contract-stabilization.md)
implements the approved stability boundary and naming decision;
[086.5, Task 086 and G06 qualified and closed](https://github.com/GProcess/universal-engine/pull/89#issuecomment-8045929060).
[Task 087.1 binary and wire inventory (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/087-1-binary-wire-inventory.md)
records the existing C ABI, wire/schema identities and applicable
compatibility evidence. [087.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/90#issuecomment-8046143536).
[Task 087.2–087.3 compatibility policy and executable qualification (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/087-2-3-compatibility-qualification.md)
records approved ABI-087-01–03 and the required installed SDK evidence.
[087.2, 087.3, Task 087 and G07 qualified and closed](https://github.com/GProcess/universal-engine/pull/91#issuecomment-8047205781).
[Task 088.1 distribution inventory (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/088-1-distribution-inventory.md)
records package membership and tracks documentation and reproducibility
findings. [088.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/92#issuecomment-8047293547).
[Task 088.2 installation and compatibility (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/088-2-installation-compatibility.md)
records clean installation, relocation and refusal controls.
[088.2 qualified and closed](https://github.com/GProcess/universal-engine/pull/93#issuecomment-8047371484).
[088.3 supply chain and security maintenance (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/088-3-supply-chain.md)
records the SBOM baseline and the approved handling policy.
[088.3 qualified and closed](https://github.com/GProcess/universal-engine/pull/94#issuecomment-8048600902).
[088.4 provenance and reproducibility (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/088-4-provenance.md)
compares the two hosted builds and a controlled local build pair.
[Task 088 and G08 qualified and closed](https://github.com/GProcess/universal-engine/pull/95#issuecomment-8048892083).
[Task 089.1 documentation audit (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/development/decisions/089-1-documentation-audit.md)
records the pinned inventory and initial repository navigation increment.
The [shared documentation layout](https://github.com/GProcess/universal-engine/pull/97#issuecomment-8050399440)
and [historical annotations](https://github.com/GProcess/universal-engine/pull/103#issuecomment-8064359673)
are integrated. [Tasks 089.1–089.4](https://github.com/GProcess/universal-engine/pull/118#issuecomment-8070361559)
closed the documentation, executable examples and independent SDK review.
[Task 089.5](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074526434)
qualified the complete RC identity and maintained OpenSSL inputs at
`576ad8151d872be1d713206dd9b59d37eb2037c3`. The
[publication receipt](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074715743)
confirms all 18 files of the 2026-12-25 prerelease.

Q-28 is assigned to 083, Q-29 to 084 and Q-30 to 085. All Q-01–30
are reassessed at integrated candidate and final gates. Historical
scenario statuses are reconciled during Task 081; earlier passing
evidence is retained only when applicable.

[Tasks 090.1 and 090.2](https://github.com/GProcess/universal-engine/pull/121#issuecomment-8074826616)
closed the candidate review and current-status correction.
[FINAL-0903-01](https://github.com/GProcess/universal-engine/pull/121#issuecomment-8075774564)
authorized the 1.0.0 build identity and final qualification.
[090.3 technical acceptance](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8076806397)
records the full matrix, independent archive audits, release manifest and SBOM.
After [separate approval](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8077283141),
the [090.4 publication receipt](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8087128703)
confirmed the stable tag, latest release and all 18 public files.

### 11.4. Exit Criteria

- Every indispensable operational obligation has supporting
  implementation and qualification evidence.
- All applicable qualification scenarios succeed.
- Windows and Linux satisfy the initial complete qualification
  requirements.
- Supported untrusted integrations provide effective protection.
- Unsupported protection requirements are refused.
- Public API and ABI contracts are documented and stabilized.
- Resource consumption and performance satisfy established
  requirements.
- Required distributions are reproducibly produced and validated.
- Applicable security and dependency findings are resolved or
  explicitly evaluated without weakening mandatory guarantees.
- Actual limitations are documented.
- Release qualification succeeds.
- The complete codebase and repository have been reviewed and justified
  refactorings completed; remaining nonblocking debt is recorded.
- Critical-path test and analysis coverage is adequate with evidence;
  applicable defects and quality findings are dispositioned.
- A professional SDK is independently usable from its delivered
  documentation, including complete stable API/ABI reference and tested examples.
- Documentation is coherent, navigable, accurate and explicit about actual
  support and limitations; historical evidence is preserved.
- Clean installation, migration/evolution/deprecation and security reporting
  are verified or documented as applicable within the approved support scope.
- A fresh cross-cutting review finds no unresolved blocking defect, and both
  the release candidate and exact final release pass all applicable gates.

Version 1.0 must not be published solely because a predetermined
date or implementation count has been reached.

## 12. Qualification Traceability

The following inventory assigns the initial planned demonstration
of each architecture qualification scenario.

| Scenario | Planned milestone | Status |
| --- | --- | --- |
| Q-01 | M02 | Qualified |
| Q-02 | M03 | Qualified |
| Q-03 | M03 | Qualified |
| Q-04 | M02 | Qualified |
| Q-05 | M03 | Qualified |
| Q-06 | M03 | Qualified |
| Q-07 | M03 | Qualified |
| Q-08 | M03 | Qualified |
| Q-09 | M03 | Qualified |
| Q-10 | M05 | Qualified |
| Q-11 | M06 | Qualified |
| Q-12 | M06 | Qualified |
| Q-13 | M04 | Qualified |
| Q-14 | M04 | Qualified |
| Q-15 | M04 | Qualified |
| Q-16 | M06 | Qualified |
| Q-17 | M06 | Qualified |
| Q-18 | M07 | Qualified |
| Q-19 | M07 | Qualified |
| Q-20 | M07 | Qualified |
| Q-21 | M07 | Qualified |
| Q-22 | M07 | Qualified |
| Q-23 | M05 | Qualified |
| Q-24 | M05 | Qualified |
| Q-25 | M06 | Qualified |
| Q-26 | M02 | Qualified |
| Q-27 | M02 | Qualified |
| Q-28 | M08 | Qualified |
| Q-29 | M08 | Qualified |
| Q-30 | M08 | Qualified |

A qualified scenario indicates that its initial milestone
scope has been demonstrated in the documented environments.

It does not establish universal qualification across all
platforms, implementations or future integration mechanisms.

The assigned milestone identifies the planned initial qualification
point.

Applicable protections and validation must be introduced earlier
whenever the associated responsibilities become available.

Privacy, portability and performance are continuous concerns
rather than activities deferred exclusively to M08.

All qualification scenarios must be reassessed during final
version 1.0 qualification.

Additional scenarios must be introduced when required for complete
operational traceability.

## 13. Implementation Decision Process

```mermaid
flowchart TD
    Requirement["Actual requirement"]
    Existing{"Existing mechanisms sufficient?"}
    Reuse["Reuse existing mechanisms"]
    Necessary{"Required in the fundamental core?"}
    Core["Implement minimal fundamental mechanism"]
    Standard["Provide replaceable or optional implementation"]

    Requirement --> Existing
    Existing -->|Yes| Reuse
    Existing -->|No| Necessary
    Necessary -->|Yes| Core
    Necessary -->|No| Standard
```

New abstractions must be justified by actual responsibilities.

An indispensable operational requirement must not be deferred
merely because a hypothetical future extension could satisfy it.

Specialized functionality may remain optional when sufficient
fundamental mechanisms already establish its integration path.

## 14. Development Workflow

Implementation proceeds through integrated functional increments.
The [development workflow (repository)](https://github.com/GProcess/universal-engine/blob/b1e3033d18879b4dfc26ba2ee58f8535c2ee96b5/development/WORKFLOW.md)
defines approval, qualification, evidence reuse and protected integration.

Detailed tasks should be established progressively according to:

- Actual implementation requirements.
- Existing code.
- Applicable architectural contracts.
- Dependencies.
- Security requirements.
- Qualification evidence.
- Identified risks.

Task boundaries may be refined when separation or consolidation
reduces unnecessary work.

Implementation decisions must remain consistent with the approved
architecture.

### 14.1. Definition of Done

A development task is completed when its applicable criteria
are satisfied:

- [ ] Responsibility and scope established.
- [ ] Applicable contracts and invariants identified.
- [ ] Technical decisions justified.
- [ ] Implementation conforms to coding standards.
- [ ] Representative positive and negative tests provided.
- [ ] Applicable builds and tests succeed, including local checks where required.
- [ ] Resource consumption measured where relevant.
- [ ] Documentation and necessary visual explanations provided.
- [ ] Changes reviewed.
- [ ] Commit, CI and integration verified.

Criteria that do not apply must be explicitly identified rather
than silently ignored.

### 14.2. Progress Reporting

Progress must distinguish:

- Approved design.
- Integrated documentation.
- Implemented functionality.
- Tested functionality.
- Qualified functionality.

A completed architecture task does not imply a completed
implementation mechanism.

## 15. Continuous Integration and Delivery

| Milestone | Planned CI/CD evolution |
| --- | --- |
| M02 | Initial artifacts, packaging and automated release delivery |
| M03 | Dynamic contract, representation and authority tests |
| M04 | Concurrency tests, sanitizers and integration tests |
| M05 | ABI, native loading and binary compatibility tests |
| M06 | Confinement, communication and boundary fuzzing |
| M07 | Composition and recursive extension tests |
| M08 | Performance regression checks, provenance, SBOM and release qualification |

These entries establish planned milestones rather than exclusive
starting points.

Required validation mechanisms must be introduced whenever their
associated risks become relevant.

The existing CI foundation must remain operational throughout
development.

Automated delivery should begin with the first usable
distributable release.

## 16. Distribution Profiles

### 16.1. Minimal Distribution

The minimal distribution supports selected integration
requirements.

It may contain:

- The necessary library components.
- Applicable public interfaces.
- Selected standard implementations.
- Required runtime dependencies.
- Relevant integration documentation.

Unused infrastructure should not be mandatory.

### 16.2. Complete Distribution

The complete distribution provides the qualified standard
foundation.

It may contain:

- Libraries.
- SDK.
- Standalone executable.
- CLI.
- Qualified standard implementations.
- Required dependencies.
- Documentation and representative examples.

The complete distribution does not imply that every possible
domain extension is included.

### 16.3. Distribution Evolution

The [distribution profiles](sdk-distribution.md) use ZIP on Windows
and TAR.GZ on Linux. See [distribution compatibility](distribution-compatibility.md)
for the supported toolchains, runtime requirements and installed paths.

Distribution profiles must reuse the same architecture rather
than introduce independent implementations.

## 17. Version 1.0 Scope

Version 1.0 establishes an operational universal foundation.

Its required capabilities include:

- Native library integration.
- Standalone operation.
- Native behavior implementation.
- Dynamic information interoperability.
- Custom representations and contracts.
- Static and dynamic contributions.
- Compatible native binary integration.
- External program integration.
- Effectively isolated untrusted integration.
- Effective authority enforcement.
- Asynchronous execution.
- Local and representative remote communication.
- Multi-instance cooperation.
- Programmable and recursive composition.
- Controlled replacement and removal.
- Custom extension points.
- Recursive extension of integration mechanisms.
- Additional compatible execution mechanisms.

Every indispensable operational responsibility defined by the
fundamental and operational architecture remains in scope.

The inventory does not replace the complete qualification
requirements.

Version 1.0 does not require complete implementations of every
computing domain.

It requires a qualified foundation that can accommodate compatible
domain functionality and future mechanisms.

## 18. Post-1.0 Evolution

Subsequent development may introduce additional:

- Functional domains.
- Platform integrations.
- Specialized representations.
- Execution models.
- Communication mechanisms.
- User interfaces.
- Security mechanisms.
- Programming and composition tools.
- Hardware integrations.

The foundation should remain stable while evolving through
explicitly versioned and compatible changes.

New requirements may justify architectural revision when
necessary.

No claim of compatibility with every unknown future technology
is established in advance.

### 18.1. M09 - Operational Software Platform

The maintainer approved the `1.1.0` build identity for integrated
qualification on 2026-12-28. The [qualification dossier (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/098-operational-platform-qualification.md)
maps the exit criteria to the [integrated results](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148292361).

Approved 2026-12-26: M09-P01–P07. Enable users and external software to
discover, select, configure, compose and invoke independent capabilities
without programming a custom C++ host. Preserve direct independent SDK
use, the existing CLI behavior and minimal mandatory core.

Use progressive hybrid architecture: implement a local on-demand host
first, with clean boundaries for future permanent services. Establish
explicit authority before effects, separate trust from permission,
retain effect-time checks, and refuse unsupported protection. Configuration
and composition are potentially untrusted inputs; neither grants authority.
Reuse V1 mechanisms and introduce optional integrations as justified.

Scope: explicit configuration, host lifecycle, contribution discovery,
extension management, generic invocation, machine-readable outputs,
declarative reusable composition, representative native and external
integrations, diagnostics and installed distribution experience.
Deferred: permanent daemon, full GUI, marketplace, Universal Development,
AI, cloud/clusters, mandatory database, general-purpose language, OS,
kernel and firmware. The approved preflight selects a distinct optional on-demand host,
independently owned environments, separate operator admission and
scoped authority, strict versioned JSON at the host boundary, existing
scalar integration profiles and resource/compatibility safeguards.
Parser selection, CLI grammar, trust policy mechanics, exact contracts,
resource thresholds and detailed implementation organization remain
decision gates. No new mandatory core dependency is authorized.

#### 18.1.1. Complete task plan

| Task | Subject | Prerequisites | Scope | Deliverable and qualification | Status |
| --- | --- | --- | --- | --- | --- |
| 091 | Operational Platform Preflight | M08 and integrated planning gate | Inventory reusable V1 mechanisms, host responsibilities, interfaces, threat model, dependencies, scenarios and reference budgets; no speculative redesign. | Architecture and gap ledger; traceability, reference measurements and approved OP-091-01–06 ([record, repository](https://github.com/GProcess/universal-engine/blob/main/development/decisions/091-operational-platform-preflight.md)). | Completed |
| 092 | Host Assembly, Configuration and Authority | 091 | Independent local on-demand environments, bounded explicit configuration, policy, lifecycle, shutdown and diagnostics; no permanent service. | Minimal host; valid/invalid configuration, independent environments, default refusal and failure cleanup. [Approved HA-092-01–06 (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/092-host-assembly.md). [Closure](https://github.com/GProcess/universal-engine/pull/127#issuecomment-8103458613) | Completed |
| 093 | Operational Discovery and Extension Lifecycle | 092 | Catalogs, metadata, compatibility, dependencies, trust, activation and explicit removal; no automatic installation or marketplace. | Operational contribution discovery and management; independent contributions, ambiguity, incompatibility, altered artifacts and active-reference removal controls. [DL-093-01–06](https://github.com/GProcess/universal-engine/blob/main/development/decisions/093-operational-discovery.md). [Closure](https://github.com/GProcess/universal-engine/pull/128#issuecomment-8120026082) | Completed |
| 094 | Generic Invocation and Command Interface | 093 | Contract selection, typed arguments, validation, results, errors, deadlines and machine-readable output; preserve V1 CLI. | Generic automatable command interface; multiple contributions, exact outputs, pre-effect refusal, bounds and observable errors. [IC-094-01–06](https://github.com/GProcess/universal-engine/blob/main/development/decisions/094-generic-invocation.md) [Closure](https://github.com/GProcess/universal-engine/pull/129#issuecomment-8121601103) | Completed |
| 095 | Declarative and Reusable Composition | 094 | Versioned declarative representation, references, inputs/outputs, sequence, conditions, bounded repetition and reuse; no new VM or general-purpose language. | Adapter reusing M07; saved/reloaded composition, both branches, recursion limits, malformed document and forbidden-effect controls. [DC-095-01–06](https://github.com/GProcess/universal-engine/blob/main/development/decisions/095-declarative-composition.md) [Closure](https://github.com/GProcess/universal-engine/pull/130#issuecomment-8128023224) | Completed |
| 096 | Representative Functional Integrations | 093, 094; final combined integration after 095 | At least two independent contributions including trusted native extension and explicitly selected external process integration; no arbitrary shell command execution. | Usable composable integrations; no core modification, real data exchange, independent effect observation and invalid input/authority refusal. [RI-096-01–06](https://github.com/GProcess/universal-engine/blob/main/development/decisions/096-representative-integrations.md) [Closure](https://github.com/GProcess/universal-engine/pull/131#issuecomment-8133267873) | Completed |
| 097 | Platform Usability, Distribution and Hardening | 095, 096 | Packaging, installation, migration, user configuration, documentation, diagnostics, confidentiality and resource measurements. | Installable platform and user journey; installed archive execution, independent SDK, dependency and compatibility checks, justified regressions only. [PD-097-01–08](https://github.com/GProcess/universal-engine/blob/main/development/decisions/097-platform-distribution.md) [Closure](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8146841688) | Completed |
| 098 | Integrated Operational Platform Qualification | 091–097 | Integrated positive/negative scenarios, V1 contracts, security, portability, performance, distributions and independent audit; no publication. | Qualified candidate and evidence dossier satisfying M09-E01–E12, exact workflow and archive receipts. [Closure](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148292361) | Completed |

```mermaid
flowchart TD
    A["091 Preflight"] --> B["092 Host and authority"]
    B --> C["093 Discovery and lifecycle"]
    C --> D["094 Generic invocation"]
    D --> E["095 Declarative composition"]
    D --> F["096 Functional integrations"]
    E --> G["097 Distribution and hardening"]
    F --> G
    E -. "Combined integration" .-> F
    G --> H["098 Integrated qualification"]
    H --> I{"Explicit publication approval"}
    I -->|"Approved"| J["Official release"]
```

Execute in dependency order. Independent contribution and test
preparation may proceed after their necessary detailed contracts are
approved; final 096 integration depends on 095. Documentation and
test preparation may overlap where independent. No implementation
starts before the integrated planning gate; no task bypasses applicable
material decision or integration gates.

#### 18.1.2. Exit criteria and evidence mapping

| ID | Acceptance evidence | Tasks |
| --- | --- | --- |
| M09-E01 | Complete user journey without compiling a custom C++ host. | 092–098 |
| M09-E02 | At least two independent contributions introduced without core modifications. | 093, 096 |
| M09-E03 | Common discovery and invocation mechanism for contributions. | 093, 094 |
| M09-E04 | Saved and reloaded composition executes with independently verifiable expected result. | 095, 096 |
| M09-E05 | Forbidden effects refused and absence independently observed. | 092–096, 098 |
| M09-E06 | Invalid inputs, exceeded limits and failures handled according to contracts. | 092–098 |
| M09-E07 | V1 public consumers remain compatible within the declared contract guarantees. | 091–098 |
| M09-E08 | Minimal SDK remains usable without the host or its functionality. | 091, 092, 097 |
| M09-E09 | Applicable Windows/Linux profiles pass required qualification. | 097, 098 |
| M09-E10 | CPU, memory, storage, startup and invocation costs measured and justified against references. | 091, 097, 098 |
| M09-E11 | Independent user journey executed from actual installed distributions. | 097, 098 |
| M09-E12 | Candidate identity and archives have integrated and independent evidence. | 098 |

Task 091 establishes reference measurements and proposes justified
quantitative acceptance thresholds where needed; no arbitrary numeric
budgets are approved by this plan. Retain applicable V1 qualification;
apply impact-based qualification, full required transition qualification
and independent actual archive audits under the active workflow.
The [separate publication approval](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148370886)
applied only to the exact 1.1.0 revision and inventory. No new product
repository or incompatible contract was authorized.

See the [approved planning record (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/m09-task-plan.md).

### 18.2. Prospective ecosystem trajectory (M10–M15)

Approved as strategic direction on 2026-12-26, not as implementation
plans, fixed release versions or delivery commitments. M09 and
[M10](#183-m10---integration-and-interoperability) are complete.
[M11](#184-m11---persistent-and-distributed-operation) is complete.
The [M12 task plan](#185-m12---universal-development-and-toolkit) is approved.
M13–M15 remain prospective. The remaining order may
be revised with explicit approval as needs and dependencies emerge.

| Milestone | Strategic objective | Representative scope |
| --- | --- | --- |
| M10 — Integration & Interoperability | Richer heterogeneous software integration | Versioned representations, adapters, languages, WebAssembly and representative functional domains |
| M11 — Persistent & Distributed Operation | Long-lived and cross-host operation | Optional daemon/services, explicit persistence, real multi-host communication and failure semantics |
| M12 — Universal Development & Toolkit | Make the foundation useful for software development | Development tools, complementary SDKs, extension development and automation |
| M13 — Universal Interaction & Intelligence | Broaden human and machine interaction | Graphical/web interfaces, visual composition, optional AI integration with explicit authority |
| M14 — Platform & System Integration | Extend the supported environments and execution mechanisms | Additional platforms, OS integration, specialized execution and representative hardware |
| M15 — Universal Ecosystem Qualification | Demonstrate an operational heterogeneous software ecosystem | Product interoperability, industrialization, security, compatibility, resource evidence and integrated qualification |

The generation objective is an operational heterogeneous software
ecosystem, not completion of every systemic or physical domain.
Products, boundaries, repositories, public contracts, exact scope,
acceptance criteria and implementation tasks require separate approval.
Apply the complete milestone planning gate before the first task of
each adopted milestone, and the separate official publication gate
after qualification. No mandatory service, centralized infrastructure,
new core dependency or incompatible change is approved by this
trajectory. Do not equate the generation objective with a mandatory
2.0.0 release: preserve semantic versioning; compatible functionality
may remain in the 1.x series. An incompatible public contract change
requires its own justified approval and a major version transition.
Other horizons remain eligible when justified by evidence.

### 18.3. M10 - Integration and Interoperability

On 2026-12-28 the maintainer approved M10-P01–P06, the ten tasks below
and twelve exit criteria. The [planning record (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/m10-task-plan.md)
documents the baseline, alternatives and remaining decisions.
Tasks 099–107 are complete through [installation and migration](https://github.com/GProcess/universal-engine/pull/148#issuecomment-8216313312).
On 2026-12-30 the maintainer selected [1.2.0](https://github.com/GProcess/universal-engine/pull/148#issuecomment-8216313645)
for Task 108. The [qualification record (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/108-interoperability-qualification.md)
maps the twelve exit criteria to the candidate checks.
[Task 108 and M10 closed](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8218005496)
on the exact revision subsequently [published as v1.2.0](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8219008778).

Run a saved workflow combining native, external and optional WebAssembly
contributions from installed distributions. Exchange bounded UTF-8, opaque
bytes and one bounded collection of versioned records through explicit
validated mappings. Use a separately built external producer in a language
other than C or C++. Preserve existing scalar paths and independent SDK use.

Aggregate integer measurements from tabular input and summarize structured
logs by severity. Reuse at least one contribution across the two applications.
Keep effects separately authorized. No implicit access, automatic installation,
general object graph, automatic converter search or mandatory runtime dependency.

#### 18.3.1. Tasks and dependencies

```mermaid
flowchart TD
    A["099 Preflight"] --> B["100 Data contracts"]
    B --> C["101 Explicit adapters"]
    C --> D["102 Native and external"]
    C --> E["103 WebAssembly"]
    D --> F["104 Host and composition"]
    E --> F
    F --> G["105 Applications"]
    F --> H["106 Security and resources"]
    G --> H
    G --> I["107 Installation and migration"]
    H --> I
    I --> J["108 Integrated qualification"]
    J --> K{"Separate publication decision"}
```

| ID | Task | Requires | Deliverable and checks |
| --- | --- | --- | --- |
| 099 | Interoperability preflight | Published 1.1.0 and approved, integrated plan | Map reusable code, costs, input limits, threat model and platform support. Compare language and runtime candidates, license, maintenance and deployment costs. Present detailed choices before implementation. [Preflight (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/099-interoperability-preflight.md) |
| 100 | Data contracts | 099 | Define bounded representations, validation, ownership and version rules. Test empty and maximum values, malformed UTF-8, binary fidelity, invalid fields, lifetimes and allocation failure. |
| 101 | Explicit adapters | 100 | Bind approved source and target identities. Verify exact round trips where promised. Refuse ambiguous, unsupported and unauthorized lossy conversions before dispatch. |
| 102 | Native and external interoperability | 101 | Add versioned exchange paths and a separately built non-C/C++ producer. Check independent fixtures, compatibility, truncation, peer failure, buffer ownership and cleanup. |
| 103 | Optional WebAssembly execution | 101 | Integrate a separately built module behind explicit admission. Verify denied imports, resource exhaustion, traps, cleanup and absence of fallback. Verify runtime-disabled builds. |
| 104 | Host and composition integration | 102, 103 | Extend explicit discovery, invocation and saved plans across the routes. Verify typed connections, version refusal, one deadline, cancellation, redaction and existing scalar behavior. |
| 105 | Representative applications | 104 | Ship reproducible examples for both domains. Compare exact outputs with independently computed results. Exercise all three routes in one saved plan and reuse one contribution across domains. |
| 106 | Security and resource review | 104, 105 | Exercise forbidden effects, revocation, hostile input, failure containment and cleanup. Compare equal-work latency, CPU, peak memory, copies, allocations, startup, idle and storage with 099 references. |
| 107 | Installation and migration | 105, 106 | Qualify optional dependencies, notices, independent SDK, offline examples and upgrade/rollback on Windows and Linux x64. No hidden downloads or default service. |
| 108 | Integrated qualification | 099–107 | Close E01–E12 against one exact candidate with applicable full matrices, original archives, checksums and independent installed execution. Publication remains separate. |

102 and 103 can run in parallel after shared contracts are approved. Prepare test vectors and denial controls early. Do not integrate the combined host until both routes are qualified.

#### 18.3.2. Exit criteria and evidence

| ID | Required observation | Tasks |
| --- | --- | --- |
| M10-E01 | Reusable foundation, gaps, trust boundaries and comparison workloads documented | 099, 106 |
| M10-E02 | Text, bytes and records retain declared meaning and reject invalid bounds or versions | 100, 102–104 |
| M10-E03 | Explicit conversions meet declared guarantees or fail before incompatible dispatch | 101, 104 |
| M10-E04 | Independently built native and non-C/C++ external producers exchange actual data | 102, 105 |
| M10-E05 | Real WebAssembly module runs within approved limits. Denied imports, traps and exhaustion are observed | 103, 106 |
| M10-E06 | Reloaded plan combines native, external and WebAssembly execution without a custom host | 104, 105, 108 |
| M10-E07 | Both domain examples match independent expected results and demonstrate reuse | 105, 108 |
| M10-E08 | Denied effects are independently absent. Failure, uncertainty and cleanup remain observable | 102–106, 108 |
| M10-E09 | Existing CLI, SDK, C ABI, protocols, plans and disabled options remain usable | 100–108 |
| M10-E10 | Paired resource measurements and justified deltas, including dependency footprint | 099, 106, 107 |
| M10-E11 | Independent installation, execution, migration and rollback on Windows and Linux | 107, 108 |
| M10-E12 | Exact candidate, workflow attempts, asset inventory and independent byte audits recorded | 108 |

Apply the active qualification policy to each increment. Resolve applicable
contract, security and dependency decisions before implementation.
Changes to material scope, dependencies or exit criteria require explicit
approval. Integrated qualification does not authorize publication.

### 18.4. M11 - Persistent and Distributed Operation

On 2026-12-30 the maintainer [approved Plan A](https://github.com/GProcess/universal-engine/pull/150#issuecomment-8219426777)
for Windows and Linux. The [planning record (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/m11-task-plan.md)
covers M11-P01–P06, alternatives and decisions reserved for each task.
The [operational preflight (repository)](https://github.com/GProcess/universal-engine/blob/main/development/decisions/109-operational-preflight.md)
maps reuse, failure tests and costs. [Task 117](https://github.com/GProcess/universal-engine/pull/169#issuecomment-8258484701)
completed the installed migration and recovery baseline. On 2026-12-31
the maintainer [selected 1.3.0](https://github.com/GProcess/universal-engine/issues/170#issuecomment-8259342414)
for Task 118 and approved the bounded hosted trials. The
[qualification record](https://github.com/GProcess/universal-engine/blob/main/development/decisions/118-integrated-qualification.md)
maps the twelve exits to candidate evidence.
[Task 118 and M11 qualified and closed](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8260824639)
at the exact revision subsequently [published as v1.3.0](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8262505110).

An operator should be able to start a long-lived host, inspect it locally, restart it with one explicitly saved non-secret checkpoint, then run a protected operation between two machines and tell what is known after a disconnect. Existing on-demand applications and library-only consumers must keep working independently.

Keep foreground operation, OS supervision, local control, storage and
network access optional. Use explicit peers and finite sessions for one
existing protected scalar operation. Authority stays with the executing
host. Never restore grants, keys or sessions from a checkpoint. Do not
retry an uncertain effect automatically.

#### 18.4.1. Tasks and dependencies

```mermaid
flowchart TD
    A["109 Operational preflight"] --> B["110 Foreground host"]
    B --> C["111 Local control"]
    B --> D["112 Checkpoint and recovery"]
    C --> E["113 Service integration"]
    D --> E
    A -->|Test readiness| F["114 Two-host operation"]
    B --> F
    E --> G["115 Interruption and recovery"]
    F --> G
    G --> H["116 Security and resources"]
    H --> I["117 Installation and migration"]
    I --> J{"Separate version decision"}
    J --> K["118 Integrated qualification"]
    K --> L{"Separate publication decision"}
```

| ID | Task | Requires | Deliverable and checks |
| --- | --- | --- | --- |
| 109 | Operational preflight | Published 1.2.0 and approved plan integrated in roadmap and decision record | Map existing ownership, authority, platform support, costs and threats. Identify feasible isolated two-host and service tests, provisioning and cleanup. Compare approaches and surface decisions before implementation. No deployment. |
| 110 | Long-lived foreground host | 109 | Implement explicit start, readiness, bounded admission, drain and stop under the approved lifecycle. Prove failed startup cleanup, repeated sessions, saturation, cancellation and pending work at shutdown. |
| 111 | Local control | 110 | Expose narrowly authorized status, drain and stop to explicit local peers. Check identity, stale endpoints, revocation, contention and cleanup. No general command execution. |
| 112 | Checkpoint and recovery | 110 | Persist only the approved workload state. Test empty state, limits, interrupted updates, contention, malformed and incompatible data, migration and restart with fresh authority. Document actual durability limits. |
| 113 | Service integration | 111, 112 | Provide opt-in supervision on both systems. Verify real start, status, stop, restart, failure reporting and removal with restricted runtime privileges. Separate setup rights from runtime rights. |
| 114 | Two-host operation | 110 and 109 test readiness | Exercise the optional remote route between distinct hosts in both directions. Check peer and contract mismatch, trust refusal, grant revocation, quotas and clean reconnection. No public listener by default. |
| 115 | Interruption and recovery | 111–114 | Deliver an operator walkthrough with observable outcomes before dispatch, after effect but before reply, on cancellation, partition and peer restart. Check a controlled effect counter for unintended replay. |
| 116 | Security and resources | 115 | Review authority, storage access, sensitive diagnostics and failure containment. Measure idle and active cost, bounded load, repeated restarts, leaks and teardown with controls and documented measurement limits. |
| 117 | Installation and migration | 116 | Qualify clean installation, upgrade from 1.2.0, rollback, state retention and removal. Repeat the operator walkthrough from extracted distributions. Verify optional dependencies, application and SDK compatibility. |
| 118 | Integrated qualification | 117 and separate version decision | Qualify one exact candidate against all exits, resolve gaps and record provenance, limitations and independent artifact audit. Prepare the release dossier separately from publication. |

After 110, local control, storage and remote work may proceed independently against the approved common lifecycle. Integrate in dependency order and recheck interactions at 115. Service work may overlap remote work. Every material API, storage, identity, security, service provisioning or packaging choice requires its own applicable decision before use.

#### 18.4.2. Exit criteria and evidence

| ID | Evidence required | Tasks |
| --- | --- | --- |
| M11-E01 | Reviewed reuse, threat and cost map, supported test environments, approved decisions and explicit deployment boundaries. | 109, 118 |
| M11-E02 | Repeated foreground sessions and fault-injected startup and shutdown traces account for all resources and outstanding work. Cancellation is not proof of completion. | 110, 115–116 |
| M11-E03 | Local control tests show allowed operations, safe refusal, stale peer rejection and no implicit grants. | 111, 116 |
| M11-E04 | Valid progress survives restart. Invalid, stale or partial state cannot create privileges or silently trigger work. Record filesystem and crash assumptions. | 112, 115, 117 |
| M11-E05 | Actual supervisor logs on each OS demonstrate opt-in operation, lifecycle, least privilege and clean removal. | 113, 117 |
| M11-E06 | Correlated sanitized receipts from two distinct hosts show both role assignments, expected results and trust, identity and authorization refusals. Loopback alone cannot close this exit. | 114, 117 |
| M11-E07 | Controlled fault traces distinguish refusal, confirmation and uncertainty, including lost replies, with no silent replay after restart. | 114–115 |
| M11-E08 | Admission, backpressure, finite sessions, storage limits and diagnostics withstand negative and sustained-load tests. Check redaction and separation of local and remote authority. | 110–116 |
| M11-E09 | Paired Release measurements with IPO disabled, separate timing and allocation runs, positive controls and samples cover startup, idle, operation and recovery. Report process and OS costs separately where observable. | 109, 116 |
| M11-E10 | Extracted installations reproduce the documented scenario, upgrade and rollback. Verify old consumers, optional profiles and the unchanged minimal dependency boundary. | 117–118 |
| M11-E11 | Exact-candidate evidence covers applicable platform and optional matrices, regression, sanitizers, assurance, SDK, benchmarks, security and integrated interactions. Resolve outstanding environmental gaps explicitly before closure. | 118 |
| M11-E12 | Independently inspect actual original artifacts, hashes, sidecars, inventories, safe extraction, shared content and revision. Record reproducible provenance and known limits before any publication decision. | 118 |

Task 109 must flag unavailable test facilities. Keep the corresponding
exits open until actual evidence is available. Approval of this plan
does not authorize machine changes or release publication. Material
changes to scope, dependencies or exit criteria require approval.

### 18.5. M12 - Universal Development and Toolkit

On 2027-01-01 the maintainer approved M12-P01–P06, Tasks 119–130 and
M12-E01–E14. See the [planning record](https://github.com/GProcess/universal-engine/blob/main/development/decisions/m12-task-plan.md).
The published baseline is v1.3.0. Keep that identity during development;
a compatible minor release is a separate decision.

Deliver optional development and reusable toolkit components in the
existing repository, with distinct responsibilities and no reverse
dependency from the mandatory engine. Reuse existing tools and engine
contracts where sufficient. Focus on C++23, the native C ABI and existing
interoperability, CLI and programmatic interfaces, Windows and Linux.

Demonstrate the installed journey: select or explicitly generate an
extension project, describe tools and authority, identify its Git
revision, validate configuration, configure/build/test, collect results,
generate metadata and package, verify integrity, admit the extension,
discover and invoke a contribution, and reproduce the journey from a
saved workflow. Show independent refusal controls for forbidden effects,
unapproved tools, altered packages and incompatible extensions. A
trusted build executable does not make project scripts trustworthy;
untrusted execution requires qualified effective isolation or refusal.

#### 18.5.1. Tasks and dependencies

| ID | Task | Requires | Deliverable and checks |
| --- | --- | --- | --- |
| 119 | Development & Toolkit Preflight | Integrated approved plan and published 1.3.0 | Map reusable mechanisms, compare integration approaches, threats and platform constraints. Establish reference measurements and outstanding decisions; no product implementation. |
| 120 | Project & Workspace Contracts | 119 | Define explicit versioned project identities, inputs, outputs and allowed directories. Validate paths, configurations, limits and ambiguous or out-of-scope access. |
| 121 | Toolkit Foundation | 119 | Provide optional reusable validation, path, file, diagnostic, result and integrity helpers. Test failures, allocations, bounds and lifetimes without adding a mandatory core dependency. |
| 122 | Tool Integration | 120, 121 | Explicitly identify, select and admit external tools. Bound arguments, environment, deadlines, cancellation and ownership. No implicit shell, installation or weaker fallback. |
| 123 | Build & Test Integration | 122 | Configure, build and test a representative C++ project using CMake, Ninja, compilers and CTest; collect bounded diagnostics and exit status; exercise build, test and environment failures. |
| 124 | Source Control & Diagnostics | 122 | Integrate read-only Git revision, status and diff inspection with bounded normalized diagnostics. No automatic commit, push, reset or remote changes. |
| 125 | Extension Development & SDK | 123 | Explicitly generate a reference extension project, build against the installed SDK, produce metadata, check existing contracts, admit and invoke an independently built extension. |
| 126 | Development Automation | 123–125 | Describe and compose saved development steps and dependencies using existing engine mechanisms. Handle limits, failure, cancellation and results without blind replay of uncertain effects. |
| 127 | Packaging & Provenance | 125, 126 | Collect explicitly authorized outputs; produce and verify manifests and hashes; check paths, duplicates, links and unexpected content. Local packaging only; no automatic publication. |
| 128 | Security & Resource Qualification | 122–127 | Exercise malformed inputs, denied authority and unadmitted tools; independently observe absent forbidden effects. Measure CPU, memory, storage, startup and invocation; verify bounded concurrency, process lifetime and cleanup. |
| 129 | Installation & Compatibility | 127, 128 | Qualify optional installed components and SDK consumers on Windows/Linux, offline use, coexistence and rollback; preserve independent engine CLI and SDK. |
| 130 | Integrated Qualification | 119–129 | Close all exits on one exact candidate with applicable full qualification and independent original archive audits. Prepare a dossier; publication remains separate. |

Tasks 120 and 121 may proceed independently after 119, and 123 and 124
after 122. Respect the remaining prerequisites and per-task material
decisions. Use existing tools rather than replacing them without evidence.

#### 18.5.2. Exit criteria and evidence

| ID | Required observation | Tasks |
| --- | --- | --- |
| M12-E01 | Architecture, reuse and trust boundaries documented | 119 |
| M12-E02 | Explicit validated projects and workspaces | 120 |
| M12-E03 | Independent reusable toolkit | 121 |
| M12-E04 | Explicitly authorized and supervised external execution | 122 |
| M12-E05 | Real project build and tests | 123 |
| M12-E06 | Verifiable Git information and diagnostics | 124 |
| M12-E07 | Independent extension generated, built and invoked | 125 |
| M12-E08 | Saved workflow reloaded and executed | 126 |
| M12-E09 | Verified artifacts and provenance | 127 |
| M12-E10 | Forbidden effects denied and independently observed absent | 128 |
| M12-E11 | Measured justified costs and bounded resources | 119, 128 |
| M12-E12 | Windows/Linux installation and compatibility | 129 |
| M12-E13 | Existing core and SDK remain independent | 121–130 |
| M12-E14 | Complete journey and original distributions qualified | 130 |

Retain SEC-STRATEGY C and the existing qualification and versioning
policies. No arbitrary numeric performance thresholds; justify any
proposed budgets with measured references. No new platforms, distributed
build orchestration, specific IDE integration, graphical IDE, new
language-specific SDKs, separate product repositories or automatic
release publication are approved by this plan.

## 19. Approved Decisions

### 19.1. Round 18 - Implementation Roadmap

| ID | Decision |
| --- | --- |
| RM-18-01 | Seven implementation milestones progress from Native Foundation to Universal Foundation Qualification. |
| RM-18-02 | Intermediate releases provide qualified usable increments according to functional progression. |
| RM-18-03 | The first integrated library and usable standalone executable are targeted for version 0.1.0. |
| RM-18-04 | Implementation proceeds through integrated functional increments rather than accumulation of isolated components. |
| RM-18-05 | Protection is integrated from the first applicable responsibilities, and untrusted execution requires effective confinement. |
| RM-18-06 | Detailed tasks are planned progressively according to actual requirements and implementation evidence. |
| RM-18-07 | Fundamental obligations remain traceable to qualification scenarios, implementations and tests. |
| RM-18-08 | Continuous integration evolves progressively with new responsibilities and boundaries. |
| RM-18-09 | Automated delivery begins with the first usable distributable release. |
| RM-18-10 | Selectable minimal and complete qualified distribution profiles are supported. |
| RM-18-11 | Version 1.0 publication requires effective qualification of indispensable obligations rather than an arbitrary schedule. |
| RM-18-12 | Post-1.0 domain functionality and additional mechanisms build on the stable foundation with versioned evolution when required. |

### 19.2. Global Architectural Decision Inventory

| Decision group | Count |
| --- | ---: |
| Foundation Decisions | 81 |
| Fundamental Model | 27 |
| Operational Architecture | 69 |
| Implementation Architecture | 25 |
| Implementation Roadmap | 12 |
| Total architectural decisions | 214 |

Coding standards are maintained separately.

Decision identifiers in this document use the `RM-RR-NN`
convention.

## 20. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Bootstrap Qualification](bootstrap-qualification.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Project Overview (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/README.md)
- [Dynamic Contracts](dynamic-contracts.md)
- [Contribution Registration and Discovery](contribution-discovery.md)
- [Resolution and Binding](resolution-binding.md)
- [Dynamic Invocation](dynamic-invocation.md)
- [Authority Enforcement](authority-enforcement.md)
- [Delegation, Restriction and Revocation](delegation-restriction-revocation.md)
