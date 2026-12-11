# Roadmap

## Current milestone

The repository bootstrap provides the build and test setup, the library version API, CLI help and
version commands, and initial documentation.

## Planned sequence

1. **Foundation.** Use the accepted [System Provider scope](docs/decisions/0002-initial-functional-scope.md)
   to drive the first invocation path. Resolve the [open design questions](docs/architecture/overview.md#open-design-questions)
   needed for that path before implementing the error and lifecycle contracts and their tests.
   Introduce reusable abstractions only when demonstrated requirements justify them.
2. **First usable engine.** Add a foreground daemon for the current OS user, local IPC, on-demand
   system information, and the logging level and shutdown controls. Authenticate local callers,
   deny by default, and test that unauthorized operations never reach a provider or runtime control.
   The [runtime specification](docs/architecture/runtime.md#first-usable-release) defines this scope.
3. **Services and providers.** Add native service integration and broader instance scopes as
   deployments need them. Validate extension boundaries against concrete integrations and use the
   first invocation path to decide which provider contracts should be shared.
4. **Orchestration.** Add events, cancellation, scheduling, and persistence as workloads justify them.
5. **Distributed operation.** Introduce node identity and remote transport for decentralized
   operation. Extend the existing authorization model to remote peers. Add coordinator support
   when justified.

Expand platform validation and the [capability catalog](docs/capabilities.md) continuously.
Phase order expresses current priorities. Dates, protocol choices, and platform rollout order
remain open. Use the [definition of done](CONTRIBUTING.md#definition-of-done) to assess completion.
