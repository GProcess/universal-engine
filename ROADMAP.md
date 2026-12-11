# Roadmap

## Current milestone

The repository bootstrap provides the build and test setup, the library version API, CLI help and
version commands, and initial documentation.

## Planned sequence

1. **Foundation.** Select a concrete provider use case during design. The choice is pending
   project owner review. Use it to scope the error and lifecycle contracts and the first capability
   invocation path. Test the contracts and introduce reusable abstractions only when demonstrated
   requirements justify them.
2. **Local runtime.** Add daemon lifecycle, local IPC, and the first capability invocation path
   for the selected use case. Authenticate local clients and explicitly authorize each operation
   before provider execution. Deny requests by default unless authorized, and test that denied
   requests never reach the provider. The authorization mechanism remains open.
3. **Providers.** Validate the extension boundary against a real integration. Use evidence from
   the first invocation path to decide which provider contracts should be shared.
4. **Orchestration.** Add events, cancellation, scheduling, and persistence as workloads justify them.
5. **Distributed operation.** Introduce node identity and remote transport for decentralized
   operation. Extend the existing authorization model to remote peers. Add coordinator support
   when justified.

Expand platform validation and the [capability catalog](docs/capabilities.md) continuously.
Phase order expresses current priorities. Dates, protocol choices, and platform rollout order
remain open. Use the [definition of done](CONTRIBUTING.md#definition-of-done) to assess completion.
