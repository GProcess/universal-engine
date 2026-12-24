# Round 72 — Extension-provided Loading

Task 076. The maintainer approved LOAD-72-01–12 following
[Task 075 closure](https://github.com/GProcess/universal-engine/pull/72#issuecomment-8023495739)
and the [Round 72 proposal](https://github.com/GProcess/universal-engine/pull/72#issuecomment-8023228254).

Option B: a specialized trusted loader contribution prepares bounded data,
then the host independently verifies and loads the selected target using
the existing native gates. No provider-supplied executable handles,
implicit target admission, new C ABI or mandatory loading dependency.

The representative loader is a trusted static C++ extension in its own
translation unit. The target is an independently built C native module.
The example versioned envelope is deliberately illustrative. Native
preparation hashes protected bytes again after host staging; the
coordinator and point gates cover the operation. The host explicitly
maintains trust, lifetime and protected staging; activation/publication
are separate, no untrusted fallback. See
[Extension-provided loading](../../docs/extension-provided-loading.md).

Full applicable qualification and independent archive audit are required.
Round 73 remains a separate decision.
