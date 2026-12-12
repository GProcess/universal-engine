# Diagnose and recover

Use an ordinary account. Preserve the checkout, uncommitted changes, configuration and
sanitized failure evidence before changing anything. Start with the [build tutorial](start.md).

## Build or test failure

- **No preset, compiler or expected header.** Check the working directory for
  [CMakePresets.json](../../CMakePresets.json), then check tool versions and the selected
  compiler in the build cache. Open the correct developer shell or select a suitable C++23
  library. Use a fresh checkout directory for a different toolchain. Repeat configure, build
  and CTest. A successful configure alone cannot show library compatibility.
- **Native target absent or ON rejected.** Inspect `UNIVERSAL_SYSTEM_NATIVE` and target
  architecture, including the compiler's target in WSL or a cross build. Use a compatible
  x64 target or the separate OFF build. Check `ctest --preset debug -N` against the
  [expected counts](start.md#run-the-presets). OFF leaves acquisition untested.
- **Native read failed.** Compare `ctest --preset debug -R system_native_synthetic` with
  `ctest --preset debug -R system_native_integration --output-on-failure`. Restricted
  sources, invalid data or topology changes can fail a real read while fixtures pass.
  Inspect [source requirements](../architecture/system-provider.md#native-sources-and-bounds)
  privately. Restore permitted access through the environment owner or use controlled
  providers. Verify again on the intended host. Never elevate to force a pass.

## Invocation or shutdown failure

- **CLI returns 2.** Check [usage](start.md#try-the-cli). Try one supported flag and expect
  exit 0. Provider calls need a trusted C++ host.
- **Denied or ambiguous.** Check the host's caller binding and member permissions against
  [visibility](../architecture/registry.md#visibility-and-authorization). Select the intended
  exact pair within authorized scope. Verify with the [controlled host](host.md).
  Denial conveys no evidence about hidden providers.
- **Unavailable or incomplete.** Check outer success before each section. Codes can be
  withheld. Have the authorized host inspect [diagnostics](../architecture/registry.md#limits-and-diagnostics)
  for failed activation or quarantine. Correct the cause and compose a fresh runtime.
  Confirm the desired section succeeds. Never assume a retry is safe.
- **Invalid state or slow stop.** Check driver overlap, outstanding work and callback
  lifetimes. Stop accepting requests, join callers, let the single driver finish and check
  the terminal snapshot and retained error. Run `ctest --preset debug -R runtime_`.
  A [deadline](../architecture/runtime.md#shutdown-budget) cannot forcibly interrupt calls.
  Preserve external resources. Terminate on uncertain integrity.

## Operations and removal

This checkout supports local builds and foreground CLI invocations. Host configuration
is C++ data. There is no daemon, installed service, persistent engine store or package
to administer. For cleanup close consumers, verify paths and remove only disposable
generated directories you created. Check for local reports or data inside first.
To change versions, keep a separate source tree, preserve application-owned data and
rebuild dependents. Verify the version and rerun tests before retiring the previous build.

[Release requirements](../releases/v0.1.0.md) cover future foreground deployment,
configuration, IPC and audit. [Supervision](../architecture/runtime.md#supervision-and-recovery)
prefers native supervision with one restart authority. Service installation, privileged
helpers, managed upgrades, backup, migration and package removal have no current procedure.

## Report a problem

For ordinary defects record revision, local changes, OS family, architecture, tool versions,
preset, native mode, minimal safe steps, expected result and redacted actual result.
Exclude hostnames, identifiers, private paths, credentials and raw diagnostics. Follow the
[security policy](../../SECURITY.md) for vulnerabilities. Keep sensitive details private.
Private reporting enablement and a supported-version policy are release prerequisites.
