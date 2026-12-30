# Two applications with one grouping module

Run these examples from a **private, trusted Release build** of the optional
host. Use only a build tree, executables, dependencies and working directory
that the build owner controls and keeps immutable during use. Never run this
deployment from an untrusted checkout or shared writable directory. Its
build-time paths and pins are for the qualification trial. For a separate
relocatable deployment see [Applications](Installed.md).

## Prepare and run

Use an x64 Linux GCC or Windows MSVC environment with CMake, Ninja, Python 3,
OpenSSL and the [pinned host JSON dependency](../../cmake/HostJson.cmake).
Run from the repository root. The explicit provisioning and qualification
commands require network access for the pinned build inputs, Rust components
and locked Cargo packages. The ordinary builds and the staged commands below
do not fetch these tools.

```sh
cmake -DUE_HOST_JSON_HEADER:FILEPATH=build/dependencies/host-json/json.hpp -P cmake/ProvisionHostJson.cmake
cmake -S . -B build/apps -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF -DBUILD_TESTING=ON -DUE_BUILD_HOST=ON -DUE_HOST_JSON_HEADER:FILEPATH=build/dependencies/host-json/json.hpp
cmake -DUE_BUILD_DIR=build/apps -DUE_QUALIFY_WASM=ON -P cmake/QualifyBoundedExchange.cmake
```

Qualification independently builds the native validator, parser and guest,
checks the two applications and stages only the parser, worker and their
identity record under the private build directory. Use the existing host
commands through this opt-in deployment. On Windows the executable suffix
is `.exe`.

```sh
build/apps/ue_applications list
build/apps/ue_applications validate --profile sample.applications --plan examples/interop/measurements-plan.json
build/apps/ue_applications compose --profile sample.applications --plan examples/interop/measurements-plan.json --request examples/interop/measurements-request.json --outcome-schema 3
build/apps/ue_applications compose --profile sample.applications --plan examples/interop/logs-plan.json --request examples/interop/logs-request.json --outcome-schema 3
python -I -B tests/interop/applications.py build/apps/ue_applications
```

On Windows pass the full executable filename to Python. The last command
rechecks the saved examples and refusal cases offline. It constructs the
expected output frames independently and compares every byte.

## Read the results

| Input | Approved operation | Expected ordered output |
| --- | --- | --- |
| [Measurements](measurements.tsv) | Sum milliseconds by key | A = 20 ms, B = 3 ms |
| [Logs](logs.tsv) | Count events by level | WARN = 2, ERROR = 1 |

The TSV files show the exact bytes embedded in the saved requests. No input
file path is passed to the producer. Base64 is an encoding and provides no
confidentiality. Use synthetic data. Changing the TSV alone does not change
a saved request. See the [independent encoder](../../tests/interop/applications.py)
for constructing the matching bytes frame. A successful schema 3 response
contains the Base64 UEBF frame in `outputs.output.value`. Its semantic ID is
`sample.grouped`, with [keyed unsigned records](../../development/decisions/100-bounded-data-contracts.md).
Keep the selected plan with the result to interpret units or event counts.

Each measurement row contains a key, canonical unsigned decimal and literal
`ms`, separated by tabs. Use 1–32 UTF-8 bytes per key. Zero is `0`.
Each log row contains a level (`DEBUG`, `INFO`, `WARN` or `ERROR`) and a
nonempty message separated by one tab. Quotes are ordinary characters.
Use strict UTF-8 without a leading BOM, no ASCII controls except separators,
and consistent LF or CRLF with an optional final line ending. Empty input
produces no records. Blank rows are invalid. Keep both limits of 8192 bytes
and 128 rows. Sums preserve first occurrence order and reject unsigned
64-bit overflow. No raw message is copied into grouping records.

Passive validation checks structure and selection. Permission to run is
checked separately. The deployment rejects prefixes, alternate sequences
and individual invocations. Failure produces no partial result. Neither
application has a receipt grant or a fallback path.

## Build the separate Applications archive

Start with the configured, clean GCC Linux or MSVC Windows x64 Release
checkout above. Reconfigure after committing any changes so the Git
revision in the build metadata matches. Add the packaging flag to the
explicit networked qualification command.

```sh
cmake -DUE_BUILD_DIR=build/apps -DUE_QUALIFY_WASM=ON -DUE_PACKAGE_APPLICATIONS=ON -P cmake/QualifyBoundedExchange.cmake
```

The archive and checksum appear in `build/apps/applications-dist`.
The [installed guide](Installed.md) explains the trust and rollback
requirements. The private stage and installed host are distinct builds.
