# Contributing

## Workflow

- Use trunk-based development with short-lived branches and pull requests against `main`. Follow
  Semantic Versioning and Conventional Commits. Write code, comments, documentation, and commit
  messages in English.
- Preserve existing user changes. Keep each change focused and incremental, and explain design
  trade-offs in the pull request. Review security-sensitive changes against the
  [threat model](docs/security/threat-model.md).
- Obtain explicit authorization before committing, pushing, or publishing on the user's behalf.

### Development strategy

Apply the workflow in proportion to the task. Explore → Design → Approve → Specify → Implement
→ Verify → Review → Integrate → Evaluate. Approve detailed contracts before implementation.
Record accepted foundational decisions in ADRs. Agents can decide routine implementation details
within an accepted contract. Foundational changes and unresolved architecture require explicit
owner approval.

- Build coherent, reviewable vertical slices. Subdivide large tasks when needed. Adjust the
  [implementation phases](ROADMAP.md#implementation-phases) using reviewed requirements,
  evidence, and actual dependencies. Use validated milestones to plan delivery.
- Use unit, contract, platform, integration, end-to-end, and risk-specific testing. Track coverage
  according to risk and set thresholds when justified. Validate development builds in the owner's
  actual environment using safe, documented scenarios. The current CI matrix covers Debug and
  Release on Windows and Ubuntu. Expand cross-platform validation as support grows.
- Use proportionate independent review. Require passing CI and explicit owner authorization
  before merging. Adopt GitHub Issues and Projects progressively alongside ADRs and the roadmap.
- Use prereleases and development artifacts when useful. Publish official releases only after
  validation and owner approval. Begin with portable binaries and instructions and introduce
  native installers and service integration progressively. Follow the [v0.1.0 readiness criteria](docs/releases/v0.1.0.md#release-readiness).
- Continue gap analysis and design other subsystems by priority while delivering the minimal
  usable engine. Start dedicated UI/UX work after the foundation phase, in parallel when the
  relevant contracts stabilize. See the [subsystem tracks](docs/vision/subsystems.md).

## Engineering standards

Seek broad capability coverage with simple implementations and low CPU, memory, and storage usage.
Prioritize correctness, security, clarity, maintainability, portability, testability,
interoperability, and reproducibility. Protect correctness, security, and readability when tuning
performance. Follow the [architecture guidance on performance](docs/architecture/overview.md#performance).

Apply KISS, YAGNI, RAII, composition over inheritance, and pay-for-what-you-use design. Introduce
generic abstractions for demonstrable needs. Avoid speculative abstractions, unnecessary
inheritance, excessive indirection, redundant wrappers, duplication, and premature optimization.
Add directories and dependencies only when required by concrete work. Ship working features with
clear limits and keep future features in the [roadmap](ROADMAP.md). Omit placeholder implementations.

### Technology evolution

Treat C++23 as the initial baseline. Validate compiler, standard-library, dependency, and target
platform maturity before adopting a later standard. Experiment in isolated changes, document
minimum toolchain versions, and validate recent toolchains in CI.

Maintain reproducible dependency baselines and apply regular, controlled updates. Automate
proposals where useful and require validation and review before merging. Give each new dependency
a concrete rationale, review its license and maintenance implications, and use the vcpkg manifest
when accepted. Replace or remove dependencies when benefits are demonstrated. Define deprecation,
migration, and retirement policies for affected technologies and their consumers.

Review technological developments regularly. Document major decisions in proportion to their
impact and address technical debt according to risk and cost. See
[ADR 0008](docs/decisions/0008-performance-and-technology-evolution.md).

## C++ conventions

Preserve the repository's formatting and configuration. Document any necessary correction.

| Element | Convention |
| --- | --- |
| Namespaces | `snake_case` |
| Classes, structs, enums, and concepts | `PascalCase` |
| Functions, variables, constants, and enum values | `snake_case` |
| Private data members | `snake_case` with a trailing underscore |
| Macros | `UPPER_SNAKE_CASE` with a `UNIVERSAL_` prefix |
| C++ filenames | `snake_case` with `.hpp` for headers and `.cpp` for sources |
| Indentation, line length, and braces | Four spaces, 100 columns preferred, K&R attached braces |

Make ownership and lifetime explicit. Use `std::expected` for expected failures and contain
exceptions at appropriate boundaries. Document public API contracts, invariants, error behavior,
thread-safety requirements, and decisions that are hard to infer from the code. Keep comments
focused on information that the code alone cannot convey.

## Documentation

Apply the [DOC001 standard](docs/design/DOC001.md) on every task.

1. Identify affected readers, contracts, decisions, risks, examples, platforms and release claims.
   Update [index relationships](docs/metadata/README.md) with the change. If nothing changes
   for readers, explain which interfaces and workflows you checked and why they are unaffected.
2. Run `python3 -B -m unittest discover -s tools/docs` and `python3 -B tools/docs/validate.py`
   from the root (use `python` on Windows). Review warnings and untracked files too.
   Record sanitized [evidence](docs/evidence/README.md) with revision, method, environment,
   commands, expected and actual outcomes, corrections, gaps and skipped checks.
3. An independent reviewer should follow tasks offline, inspect both trace directions, compare
   assertions with claims, check accessibility and verify failure paths. After integration,
   reconcile the actual merged revision with push jobs and preserve any discrepancies.

Update documentation in the same change as the implementation. Use Markdown for guides,
Doxygen-compatible comments for API documentation, and ADRs for decisions and rationale. Keep
contract requirements in the linked specifications and implementation and validation status in the
capability catalog. Use the [Universal Capability Atlas](docs/vision/capability-atlas.md) for
prospective domains. Label planned requirements, illustrative examples, proposed identifiers,
aspirational targets, and unresolved details. Keep implementation and support claims tied to
tested behavior.

As features land, cover installation and usage, development and contribution, architecture and
design, public APIs, configuration, security and threat models, protocols and data formats,
extension development, deployment and operations, performance and benchmarking, troubleshooting,
and feature and platform compatibility. Update the [capability catalog](docs/capabilities.md)
when support changes.

### Visual and interactive documentation

Write comprehensive, professional, accessible public documentation in English. Use visuals and
interactive content where they clarify precise technical explanations.

- Diagram architecture, dependencies, data flows, and component interactions. Use sequence
  diagrams for protocols and interactions, and state diagrams for lifecycles and state machines.
  Show security boundaries and authorization decisions where relevant.
- Use measured charts for performance and screenshots or technical illustrations where they aid
  understanding. Label conceptual or planned content. Keep visuals synchronized with the
  implementation and omit decorative, inaccurate, or redundant graphics.
- Prefer Mermaid for Markdown diagrams and SVG for suitable vector illustrations. Prefer
  version-controlled diagram sources and retain editable files for generated visuals where
  practical. Keep published assets reasonably sized and provide accessible text alternatives.
- On the future website, use interactive examples, simulations, searchable references, and
  compatibility matrices where useful. Consider static and printable alternatives for important
  interactive content. Keep documentation tooling independent of the engine runtime and its
  dependencies. Website technology remains undecided.

## Local checks

Run the relevant checks from the repository root. Start in an x64 MSVC developer shell on Windows.
For changes that require both configurations, use the commands below.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug --output-on-failure

cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure

git diff --check
```

The shared `.clangd` configuration reads `build/debug/compile_commands.json` from the standard
Ninja Debug preset directory. From the repository root, generate it with the usual Debug build
prerequisites installed. On Windows, use an x64 MSVC developer shell.

```sh
cmake --preset debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

The preset leaves compilation database export disabled by default. Configuration generates the
file before any build. The shared path points to Debug flags and assumes the standard build
directory. A different build directory needs an explicit clangd database location. Keep generated
compilation databases in the ignored build directory.

## Definition of done

- The feature works through its intended interfaces, handles errors, and manages resources correctly.
- Security and permission requirements are addressed, and platform limitations are documented.
- Relevant unit and integration tests cover behavior and failure paths. Required builds and tests pass.
- Documentation and capability status reflect actual behavior. Incomplete work is marked accurately.
- Performance impact is considered, and any added dependencies are justified.
