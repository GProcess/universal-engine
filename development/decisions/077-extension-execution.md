# Round 73 — Extension-provided Execution

Task 077. The maintainer approved EXEC-73-01–12 following
[Task 076 closure](https://github.com/GProcess/universal-engine/pull/73#issuecomment-8027041658)
and the [Round 73 proposal](https://github.com/GProcess/universal-engine/pull/73#issuecomment-8024097076).

Option B: optional typed executor point with explicit independent
provider and target admission. The representative trusted static
executor selects a one-shot deferred submission. The host owns the
worker and completion, releases it only after provider validation and
renewed admission, and joins before returning. Pure native target
profile only; protected/untrusted/unsupported isolation requests refuse.
Stable caller-owned data and leases, explicit worker/argument limits,
one stop token and absolute deadline, typed owned result and structured
failure. No mandatory scheduler, new C ABI, dependency or detach.

See [Extension-provided Execution](../../docs/extension-provided-execution.md).
Full applicable remote qualification and independent archive audit are
required. Round 74 is a separate material decision.
