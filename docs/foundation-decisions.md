
# Foundation Decisions

## Purpose

This document records the approved foundational decisions governing
the design, implementation, validation and evolution of Universal Engine.

It is the canonical reference for the project's foundational decisions.
It is intended for developers, contributors, maintainers, architects,
reviewers and artificial intelligence assistants.

## Decision Management

Each decision has a permanent identifier following the format:

    FD-RR-NN

Where:

- `FD` identifies a foundation decision.
- `RR` identifies the decision round.
- `NN` identifies the decision within that round.

All decisions in this document have been approved.

Approval establishes a design requirement or direction. It does not imply
that the corresponding functionality has already been implemented or validated.

Decisions may be refined or superseded through documented changes.
Their identifiers and historical records must be preserved.

## Decision Index

| Round | Subject | Decisions |
| --- | --- | ---: |
| 01 | Universal Vision | 8 |
| 02 | Universal Coverage | 10 |
| 03 | Fundamental Primitives | 13 |
| 04 | Extension Architecture | 14 |
| 05 | Minimal Core | 10 |
| 06 | Architecture and Contracts | 14 |
| 07 | Repository and Development Environment | 12 |
| | Total | 81 |

## Round 01 — Universal Vision

### FD-01-01 — Engine Forms

Universal Engine must accommodate multiple forms of operation, including
embedded libraries, daemons, standalone processes, services and distributed
engines.

### FD-01-02 — Core Autonomy

The core must be capable of operating autonomously with its fundamental
primitives, without requiring domain-specific extensions.

### FD-01-03 — Extension Uniformity

Internal and external functionality must share a common conceptual model,
with mechanisms adapted to their respective integration methods.

### FD-01-04 — Mechanism Replacement

Extensions may replace existing mechanisms when their contracts and
fundamental security invariants remain satisfied.

### FD-01-05 — Self-Extension

The engine must support the creation, registration and utilization of new
extensions through its own capabilities, subject to explicit permissions
and policies.

### FD-01-06 — Distribution and Composition

Engine instances must be capable of operating independently or together,
locally or remotely, with optional coordination.

### FD-01-07 — Core Evolution

After version 1.0.0, the core should remain as stable as possible while
retaining the ability to evolve when necessary through documented and
versioned compatibility mechanisms.

### FD-01-08 — Version 1.0.0 Completeness

Version 1.0.0 must provide operational fundamental primitives and demonstrate
extensibility through representative scenarios.

No specific application domain may be required by the core.

## Round 02 — Universal Coverage

### FD-02-01 — Conceptual Coverage

The architecture must pursue exhaustive conceptual coverage without
arbitrarily excluding known or future computing domains.

Universal coverage is a design objective that must be evaluated through
explicit coverage analysis and representative validation.

### FD-02-02 — Fundamental Primitive Selection

The engine must provide all necessary irreducible primitives.

Other concepts should be derived from or composed using existing primitives
whenever this preserves their essential properties and guarantees.

### FD-02-03 — Generic and Specialized Representation

The engine must provide an extensible generic model with specialized
representations whenever necessary.

### FD-02-04 — Abstraction Levels

Multiple compatible abstraction levels must be supported, including
low-level and high-level access according to the requirements of each use case.

### FD-02-05 — Unknown Functionality

The architecture must accommodate custom capabilities, types, contracts
and mechanisms without relying on a closed catalog of predefined categories.

### FD-02-06 — Abstraction Overhead

Direct access and optimized execution paths must be supported whenever
compatible with the applicable contracts and security guarantees.

Unnecessary abstraction overhead must be avoided.

### FD-02-07 — Extension Dependencies

Extensions may depend on, compose and provide mechanisms for other extensions.

Dependency cycles, compatibility and permissions must be validated.

### FD-02-08 — Contracts and Implementations

Fundamental contracts must be separated from their replaceable implementations
whenever this separation provides meaningful extensibility.

### FD-02-09 — Universal Validation

Universal coverage must be evaluated through comprehensive conceptual mapping
and representative tests involving substantially different domains and
integration mechanisms.

### FD-02-10 — Limit Management

The engine must avoid artificial limitations.

Technical, operational and security limitations must remain explicit and
adaptable whenever possible.

## Round 03 — Fundamental Primitives

### FD-03-01 — Data Model

The engine must support a hybrid data model encompassing native typed data,
dynamic representations, binary data and opaque data.

### FD-03-02 — Type System

The type system must accommodate fundamental, custom, composite and opaque
types, together with extensible schemas.

### FD-03-03 — Identity and References

Logical identity, location, address, reference and handle must remain
distinct concepts with explicitly defined semantics.

### FD-03-04 — Resource Model

The resource model must accommodate local, remote, physical, virtual,
temporary and persistent resources.

Resource ownership and lifetime must be explicit.

### FD-03-05 — Capabilities and Operations

A capability describes available functionality.

Operations and contracts define the concrete interactions through which
that functionality can be utilized.

### FD-03-06 — Contracts

Contracts must be extensible, versioned and verifiable.

Relevant guarantees, constraints, requirements and effects must be explicit.

### FD-03-07 — Execution

Execution must use a common conceptual model of invocation and context.

The model must accommodate multiple execution modes without imposing
a single implementation mechanism.

### FD-03-08 — Outcomes and Errors

The outcome model must distinguish success, failure, partial results,
cancellation, expiration and indeterminate outcomes whenever relevant.

### FD-03-09 — Communication

The engine must support generic and extensible interaction mechanisms,
including direct calls, messages, events and streams.

### FD-03-10 — State and Temporality

State, time, ordering, synchronization and consistency must be explicit
whenever required by the applicable contracts.

Persistent storage must not be universally mandatory.

### FD-03-11 — Composition

Composition must be programmable and extensible.

It must accommodate data flow, control flow, dependencies and dynamically
defined behavior.

### FD-03-12 — Authority and Context

Interaction contexts must be explicit or associated through verifiable
mechanisms.

They must accommodate identity, permissions, limits and controlled
propagation of authority.

### FD-03-13 — Fundamental Boundary

The engine must preserve a minimal set of fundamental invariants and
contracts.

Their mechanisms may be replaced when the associated guarantees remain
satisfied.

## Round 04 — Extension Architecture

### FD-04-01 — Extension Model

The engine must provide a common universal extension mechanism with
specialized contracts appropriate to the nature of individual contributions.

### FD-04-02 — Extension Points

Extension points must be open, customizable, versioned and recursively
extensible.

### FD-04-03 — Extension Description

Extensions must provide common metadata accessible through declarative
or programmatic mechanisms.

External description formats must remain adaptable.

### FD-04-04 — Bootstrap

The engine must provide a minimal bootstrap mechanism and an initial
integration mechanism capable of introducing additional extension loaders.

### FD-04-05 — Internal and External Integration

Internal and external extensions must share a common contribution model,
regardless of their loading or connection mechanisms.

### FD-04-06 — Extension Lifecycle

Extensions must support immediate, deferred or on-demand activation.

Unloading must be supported whenever the applicable lifetime, execution
and safety guarantees permit it.

### FD-04-07 — Implementation Replacement

Implementation replacement must be configurable and controlled.

Replacement during operation must be supported whenever permitted by
the applicable contracts.

### FD-04-08 — Dependencies and Resolution

Extension dependencies must be explicit, versioned and identifiable as
mandatory or optional.

Dependency resolution must be deterministic and include cycle validation.

### FD-04-09 — Compatibility

Contracts and binary interfaces must be versioned independently.

Compatibility adaptation and negotiation must be supported whenever possible.

### FD-04-10 — Trust and Isolation

Untrusted extensions must be isolated by default.

Direct native execution within the engine's process must be restricted
to explicitly approved code.

### FD-04-11 — Installation and Distribution

Extensions may originate from local or remote, public or private sources.

Manual and automated integration must be supported without requiring
a centralized repository.

### FD-04-12 — Extensible Interfaces

Extensions must be capable of contributing interfaces, commands, editors,
visualizations and interactive components through appropriate contracts.

### FD-04-13 — Administration and Self-Extension

Extension installation, configuration, activation and creation must be
exposable as engine capabilities under explicit authorization.

### FD-04-14 — Extension Granularity

All relevant domains and mechanisms must be extensible through a minimal
set of generic extension points.

Extensibility must not require every individual internal function or class
to be independently replaceable.

## Round 05 — Minimal Core

### FD-05-01 — Core Boundary

The mandatory core must contain only the primitives, invariants and
mechanisms that cannot be correctly provided by extensions.

### FD-05-02 — Internal Organization

Internal responsibilities must be strongly cohesive and shared whenever
appropriate.

The architecture must not impose a predetermined number of modules or layers.

### FD-05-03 — Initial Integration Mechanisms

The initial distribution must support controlled static and dynamic native
registration and integration.

Operational isolated integration must be provided for untrusted code.

### FD-05-04 — Fundamental Dependencies

The standard library must be preferred.

External libraries are permitted when they reduce overall complexity
or improve the applicable guarantees.

### FD-05-05 — Resource Consumption

The engine must favor on-demand activation and proportional resource
allocation.

Unnecessary permanent services and background activities must be avoided.

### FD-05-06 — Persistence and Configuration

The core must be usable without persistent storage.

Configuration and persistence mechanisms must be extensible, with minimal
initial implementations provided where necessary.

### FD-05-07 — Execution and Distribution

An operational embedded library and standalone host must be provided.

Representative interactions between multiple engine instances must be
demonstrated.

Specialized services, deployment models and distributed topologies must
remain extensible.

### FD-05-08 — Initial Interfaces

The initial distribution must provide a minimal command-line interface
and programmatic interfaces.

Extensions must be able to introduce additional interfaces.

### FD-05-09 — Initial Composition

Fundamental composition primitives must be operational.

Dynamic composition must be demonstrated without requiring a specialized
programming language or editor in the initial distribution.

### FD-05-10 — Version 1.0.0 Qualification

Version 1.0.0 must validate fundamental primitives, security guarantees,
contracts and representative integration scenarios.

Domain-specific functionality and nonessential advanced mechanisms must
remain outside the mandatory release scope.

## Round 06 — Architecture and Contracts

### FD-06-01 — Internal Architecture

The architecture must use a portable fundamental library, strongly
cohesive components and extensible implementations.

Unnecessary mandatory abstraction layers must be avoided.

### FD-06-02 — Contribution Registration

The engine must provide a common generic contribution registration mechanism.

Specialized contracts and indexes may be introduced where necessary.

### FD-06-03 — Public Interfaces

The engine must provide a native C++ API, a versioned C ABI for binary
boundaries and extensible communication contracts.

### FD-06-04 — Public Compatibility

C++ source compatibility must be documented.

Binary interfaces must be independently versioned, and external contracts
must support compatibility negotiation where applicable.

### FD-06-05 — Representation and Memory

Native typed values, views, handles and dynamic representations must be
used according to their respective requirements.

Ownership must be explicit and conversions must be controlled.

### FD-06-06 — Resource Management

Resource management must follow RAII, explicit ownership and controlled
borrowing.

Shared ownership must only be introduced when justified.

### FD-06-07 — Execution and Concurrency

Direct execution must be preferred whenever appropriate.

Asynchronous execution mechanisms and extensible schedulers must be
introduced according to actual requirements.

### FD-06-08 — Implementation Resolution

Implementations must support explicit or automatic resolution based on
contracts, compatibility, availability, policies and preferences.

Resolution must produce deterministic results for equivalent inputs
and relevant system state.

### FD-06-09 — Initial Communication

The initial distribution must provide common communication contracts
and a minimal operational local transport.

Additional transports and communication mechanisms must be extensible.

### FD-06-10 — Isolation and Privileges

Explicitly approved native extensions may execute within the engine's process.

Untrusted extensions must execute under effective isolation.

Privileged components must remain separated and accessible through
controlled mechanisms.

### FD-06-11 — Replacement and Unloading

Implementation replacement and unloading must account for active references,
dependencies and ongoing operations.

Restart-based replacement must remain available when live replacement
cannot preserve the required guarantees.

### FD-06-12 — Error Management

The engine must use typed outcomes and extensible error representations.

Native diagnostic information must be preserved, with appropriate
translation at integration boundaries.

### FD-06-13 — Validation Strategy

Validation must progressively include unit tests, contract tests,
integration tests, security tests, extension conformance tests and
performance measurements.

### FD-06-14 — Development Order

Implementation must proceed incrementally through small, verifiable
functional paths.

Detailed contracts must be defined according to the needs of the current
development milestone while respecting the approved foundational decisions.

## Round 07 — Repository and Development Environment

### FD-07-01 — Repository Restart

The previous implementation must be preserved in a renamed and archived
repository.

A new repository named `universal-engine` must be created with a clean
development history.

### FD-07-02 — Implementation Language

C++23 must be used as the primary implementation language.

A C ABI and additional interoperability mechanisms must enable integration
with other programming languages.

### FD-07-03 — License and Visibility

The project must be publicly available and licensed under the Apache
License, Version 2.0.

### FD-07-04 — Toolchain

The project must use CMake and Ninja.

MSVC, GCC and Clang must be supported according to their respective
platforms and applicable development requirements.

### FD-07-05 — Initial Platforms

Windows must be the primary development platform.

Linux must be validated in parallel.

Additional platforms must be supported progressively.

### FD-07-06 — Dependency Management

The initial implementation must have no mandatory third-party library
dependencies.

vcpkg or another appropriate integration mechanism may be introduced
when justified by actual requirements.

### FD-07-07 — Repository Organization

The repository must begin with a minimal structure.

Additional files, directories and components must be introduced according
to actual responsibilities and development requirements.

### FD-07-08 — Development Conventions

The project must use consistent development conventions and automated
formatting.

The primary C++ namespace must be `ue`.

Project code and documentation must be written in English.

### FD-07-09 — Documentation

Documentation must be comprehensive, visual, versioned and canonical.

It must be accessible and usable by humans and artificial intelligence
assistants, including for independent project continuation.

### FD-07-10 — Version Control and Continuous Integration

Development must use small, coherent commits.

The main branch must be protected.

Development branches must be used where appropriate.

Continuous integration must provide Windows and Linux validation.

### FD-07-11 — Versioning

The project must follow Semantic Versioning.

Versions preceding the first stable release must use the `0.x` series.

Version 1.0.0 must only be published after the applicable qualification
requirements have been satisfied.

### FD-07-12 — Development Method

Development must be performed manually through collaborative design,
implementation, compilation, review and validation.

The project owner writes the code with interactive assistance.

Architectural decisions must be made progressively and explicitly.

Autonomous implementation through Codex is not part of the current
development workflow.

## Governing Principle

Universal Engine must be universal by construction rather than through
the accumulation of domain-specific functionality.

The mandatory core must remain minimal while providing the fundamental
primitives and mechanisms required for comprehensive extensibility.

Its architecture must accommodate internal, external, native, remote,
declarative, composed and future compatible implementations.

Universality must not compromise correctness, security, maintainability,
portability or resource efficiency.

The absence of artificial architectural restrictions does not imply
the absence of technical, physical, operational or security constraints.

## Historical Reference

The previous implementation is preserved at:

https://github.com/GProcess/universal-engine-legacy

The archived implementation is a historical and technical reference.
It does not impose architectural or implementation compatibility
requirements on the new project.
