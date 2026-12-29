# Universal Engine Applications

This optional x64 package runs two local examples. It contains a dedicated
host, a trusted Rust parser process and a trusted worker process with an
embedded WebAssembly guest. The guest has no filesystem or network imports.
The native code and both OS processes run with the caller's authority.
Use synthetic inputs. Nothing starts on extraction.

## Approve and install

1. Obtain the archive and its exact SHA-256 through a trusted channel.
   Check the platform, compiler, revision and digest before extraction.
   The adjacent checksum alone cannot authenticate its own origin.
2. Extract into a fresh private prefix. Keep the directory layout, executable
   permissions and regular files. Check the complete inventory and SHA256SUMS
   against the verified archive. On Linux use `sha256sum -c SHA256SUMS`.
   On Windows use `Get-FileHash -Algorithm SHA256` for each listed file.
3. The administrator must approve this exact build, installation location
   and dependency set. Protect the whole prefix, ancestors, loader paths,
   working directory and dependencies from replacement through process exit.
   Use an ordinary account to run it. Do not rely on an untrusted PATH,
   working directory, adjacent checksum or a previous build's approval.
4. Use a compatible Linux x64 system with procfs, glibc, GCC runtimes
   and OpenSSL 3 Crypto, or Windows x64 with the compatible Microsoft
   Visual C++ runtime. Inspect native dependencies before approval.
   No Rust, CMake, Python, compiler, network or background service is
   needed to run the examples.

The host locates its own image and fixed companions in bin/applications.
Their identities and the embedded guest identity are bound at build time.
A missing or mismatched companion stops startup. Never repair a deployment
by changing a pin or mixing files from different archives.

## Run offline

From the approved prefix on Linux, run the following commands. In PowerShell
use the same arguments with `./bin/universal-engine-applications.exe`.

```sh
./bin/universal-engine-applications list
./bin/universal-engine-applications validate --profile sample.applications --plan examples/measurements-plan.json
./bin/universal-engine-applications compose --profile sample.applications --plan examples/measurements-plan.json --request examples/measurements-request.json --outcome-schema 3
./bin/universal-engine-applications validate --profile sample.applications --plan examples/logs-plan.json
./bin/universal-engine-applications compose --profile sample.applications --plan examples/logs-plan.json --request examples/logs-request.json --outcome-schema 3
```

The requests embed the sample TSV bytes. Editing a TSV file does not
change a request. Measurements sum milliseconds (A 20, B 3). Logs count
events (WARN 2, ERROR 1). The result is a Base64 UEBF frame in
`outputs.output.value` with ordered keyed unsigned totals. Base64 provides
no confidentiality. A failure must have no output. Keep the plan with
the result for units and interpretation.

## Change or remove

Stop callers and wait for both children to exit. Install each update
beside the previous prefix and verify and approve it independently.
Run both examples before switching callers to the new absolute executable.
Reapprove after relocation. Roll back by selecting the retained prefix
with its matching plans, dependencies and still-valid approval. A prior
Runtime without Applications retains only its original functionality.
Never overlay an SDK or transfer grants. Remove only an unused dedicated
prefix. No registration or system service needs removal.

## Provenance and notices

See build-info.txt, deployment.json, SHA256SUMS, LICENSE and licenses/.
The active locked Rust graph uses Wasmi, wasmi_core, wasmi_ir and
wasmi_collections 2.0.6, wasmparser 0.228.0, bitflags 2.13.3, spin 0.9.9
and libm 0.2.16. The wasmi and wasm-tools notices cover the upstream
workspaces. Cargo.lock includes inactive options. The Rust standard
library notices and Cargo third-party notices accompany the build.
The host uses nlohmann/json 3.12.0. System libraries remain external.
