# Optional operational host

The legacy executable and core library remain independent of the host.
The private host build remains off by default. With both UE_BUILD_APP
and UE_BUILD_HOST enabled, Runtime and Complete include the passive
host, its JSON examples and the parser license. SDK stays independent.
See the [installed walkthrough](../docs/user-guide.md#optional-operational-host)
and the [Task 097 decisions](decisions/097-platform-distribution.md).

Provision the pinned MIT-licensed nlohmann/json single header explicitly:

```sh
cmake -DUE_HOST_JSON_HEADER=build/dependencies/host-json/json.hpp -P cmake/ProvisionHostJson.cmake
cmake -S . -B build/host -DUE_BUILD_HOST=ON -DUE_HOST_JSON_HEADER=build/dependencies/host-json/json.hpp
cmake --build build/host
ctest --test-dir build/host -R '^ue[.]host' --output-on-failure
```

Configuration checks the exact SHA-256 digest and copies the verified input
into the private build tree. Configuration does not download dependencies.
The upstream license is retained in licenses/nlohmann-json-3.12.0.txt.

The original host entry points are
`--help`, `--version`, and `check [--config PATH]`. No argument displays
help. The check command validates configuration, starts an empty environment,
checks capacity, and stops it. Example:

```json
{"schema":1,"limits":{"max_contributions":64}}
```

The contribution capacity is an integer from 1 through 1024 (default 64).
Configuration cannot establish authority. The schema rejects unknown or
duplicate fields, unsupported versions, malformed UTF-8, BOM, NUL, extra
documents and over-limit input. The private parser bounds document bytes,
depth, events, and key lengths. The file adapter accepts a checked regular
file, reads at most the byte limit plus one, and has no hard I/O timeout.

The private environment owns its catalog and transitions through Created,
Running, Discovering, Invoking and Stopped. It does not expose a grant to configuration
or the CLI. Trusted host approval binds one exact operation and requirement
to a finite deadline, independently of admission. Each invocation retires
its controlled authority on normal or exceptional exit. Synchronization and
referenced resource lifetimes remain the responsibility of the trusted caller.

## Discovery and lifecycle

See [DL-093-01–06](decisions/093-operational-discovery.md). Enabled host
builds link the native loader privately (CNG on Windows x64, OpenSSL
Crypto and the platform dynamic loader on glibc Linux x64). The default
entry point supplies an empty inventory. It cannot load an arbitrary
file. The capacity deployment has separate admission requirements.

| Command | Observable result |
| --- | --- |
| `inspect --metadata PATH` | Read a single regular file and validate [V1 metadata](../docs/extension-discovery.md) or [schema 2](../docs/extension-dependencies.md). Show the declared identity, version, schema and counts. No trust evaluation or code entry. |
| `list [--config PATH]` | Show declared offers without activation or report an empty inventory. |
| `activate --profile ID [--config PATH]` | Require an exact, unique trusted deployment profile. List active contributions after complete validation, withdraw them and report omitted optional dependencies, released instances and retained modules. |

A private deployment calls RunHost with immutable profile inputs, stable
canonical contracts and independently established observations. The
deployment is responsible for provenance, trusted import closure, process
integrity, loader configuration and path protection as described in the
[native loader contract](../docs/native-extension-loading.md). The host
rechecks the actual protected artifact through the V1 loader. Neither
metadata nor a configuration file can provide these policies. Test-only
binaries assume a controlled build directory and toolchain. They are
never installed or linked into the default application.

```mermaid
flowchart TD
    A["Select one deployment profile"] --> B["Check bounds, trust and dependency plan"]
    B --> C["Prepare and load in dependency order"]
    C --> D["Activate and stage verified leased offers"]
    D --> E["Observe complete catalog"]
    E --> F["Withdraw in reverse dependency order"]
    C -->|Failure| F
    D -->|Failure| F
    F --> G["Report operation and cleanup outcomes"]
```

Discovery runs synchronously. A visitor may copy a listing, request a
tracked lease or withdraw a particular instance. Reentrant mutations
are refused. A live lease blocks final release after withdrawal. The
caller can drop it and explicitly finish the same withdrawal. Close
the request before destroying deployment owners. Failed native attempts
can leave effects and dependent instances can block cleanup. The host
never retries an uncertain native release. A released instance does
not imply unloading the module.

The discovery CTest uses independently built producer variants and checks
entry markers in fresh processes. With benchmarks enabled, build targets
`ue_host_discovery_allocation_benchmarks-run` and
`ue_host_discovery_benchmarks-run` separately. The direct V1 and host
operations each process one module, two owned listings and explicit
retirement. The host additionally validates and maintains its combined
catalog. Setup and marker I/O are excluded from timing. After warmup,
15 alternating samples per role share a process and retain OS references
within the V1 budget. C++ allocation counts exclude native loader and C
allocator internals. No general timing or total memory guarantee follows.
Distribution and installation changes remain deferred to Task 097.

## One invocation

```sh
universal-engine-host invoke --profile demo.fixture --request request.json
```

Append `--config PATH` for explicit host configuration. Arguments appear
in the order shown. Use a regular local file for each document. The
example selects the isolated test inventory. The default executable has
no enabled profiles, so a valid request for this profile returns
`not_found` before any load. A deployment supplies stable offers, operation
admission and separate live effect approval. Neither JSON file supplies
code, executable paths, trust or authority.

Save the following as `request.json` for the example.

```json
{
  "schema": 1,
  "contribution": {"id": "demo.scalar", "version": "1.1.0"},
  "contract": {"id": "demo.scalar_contract", "version": "1.0.0"},
  "inputs": {"input": {"type": "uint64", "value": "41"}},
  "timeout_ms": 5000
}
```

Every field is required. Field order is immaterial. The strict UTF-8
profile allows up to 16384 bytes per file, depth 4 (root 1), 256 SAX
events and 64 decoded bytes per key. Reject duplicate decoded keys,
extra fields, a BOM, raw NUL, comments, invalid escapes and trailing data.
Qualified IDs use the existing lower-case dotted grammar with at most
127 bytes. Versions have three dot-separated unsigned 32-bit components.
The only input and output type is `uint64`, encoded as a string to preserve
all digits through JSON consumers. Its range is 0–18446744073709551615
before contract-specific validation. Use unsigned decimal digits without
leading zeros except for zero itself, including in version components.

```mermaid
flowchart TD
    R["Read one bounded request"] --> S{"Exact declared offer and contract?"}
    S -->|No| F["Record refusal"]
    S -->|Yes| A["Stage the approved profile"]
    A -->|Failed| C["Explicit cleanup"]
    A -->|Ready| B["Acquire lease and bind"]
    B --> G{"Current admission and required grants?"}
    G -->|No| C
    G -->|Yes| I["Invoke with effect-time checks"]
    I --> V["Validate and copy output or preserve failure"]
    V --> C
    C --> O["Emit one record"]
    F --> O
```

The integer `timeout_ms` ranges from 1 through 60000. The work budget
starts on command entry and includes reads, assembly and validation.
The monotonic deadline is checked at host-controlled boundaries. Already
running synchronous I/O or native code may return late. Expiry prevents
new work once observed and suppresses late output. Explicit cleanup
continues outside the budget. A timeout does not undo an effect.

On success the test deployment writes these exact fields as one compact
JSON object and a single LF.

```json
{"schema":1,"ok":true,"code":"ok","phase":"complete","deadline_expired":false,"native_code_may_have_run":true,"producer_called":true,"managed_effect":"none","cleanup":"complete","outputs":{"output":{"type":"uint64","value":"42"}}}
```

Require exit zero, a complete record and `ok:true`. Handled errors return
nonzero and `outputs:null`. The output limit including LF is 4096 bytes.
Trusted producers must leave the command streams to the host. A failed
write or flush can leave a missing or incomplete record. Never infer
that no action occurred from a missing response or retry automatically.

| Field | Interpretation |
| --- | --- |
| `code`, `phase` | First failure and its stage. See the [closed vocabulary](decisions/094-generic-invocation.md#approved-decisions). |
| `deadline_expired` | The work deadline was observed to expire, possibly alongside an earlier failure. |
| `native_code_may_have_run` | Loading can execute code even before a contribution call. |
| `producer_called` | The selected contribution callback was entered. |
| `managed_effect` | `none`, `entered`, `completed` or `unknown` describes the host-mediated action only. Trusted native code is not sandboxed. |
| `cleanup` | `not_needed`, `complete` or `unconfirmed`. Explicit release can succeed while the OS module remains retained. |

The discovery probes also compare equal-work scalar invocation against
direct V1 on one producer, including activation, binding and release.
These paired measurements exclude JSON parsing and process startup.
The separate Release process probe measures the test executable with
two modules, request file and exact expected record over 15 launches
after warm-up. It measures wall time, not peak memory or CPU usage.

## Declarative composition

Save a plan separately from its run input. In the isolated deployment
that declares the example offers, the following commands validate and
execute the same plan. Both accept an optional final `--config PATH`.
The default host has no declared profiles.

```sh
universal-engine-host validate --profile demo.fixture --plan plan.json
universal-engine-host compose --profile demo.fixture --plan plan.json --request run.json
```

Save this as `plan.json`.

```json
{
  "schema": 1,
  "plan": {"id": "demo.plan", "version": "1.0.0"},
  "entry": "root",
  "definitions": [
    {
      "name": "inc",
      "kind": "sequence",
      "nodes": [
        {
          "name": "step",
          "contribution": {"id": "demo.scalar", "version": "1.0.0"},
          "contract": {"id": "demo.scalar_contract", "version": "1.0.0"},
          "inputs": {"input": {"input": "input"}}
        }
      ],
      "outputs": {"output": {"node": "step", "output": "output"}}
    },
    {
      "name": "root",
      "kind": "repetition",
      "max_iterations": 2,
      "predicate": {
        "input": "input",
        "op": "less_than",
        "constant": {"type": "uint64", "value": "42"}
      },
      "body": {"definition": "inc", "inputs": {"input": "input"},
               "outputs": {"input": "output"}},
      "finalizer": {"definition": "inc", "inputs": {"input": "input"},
                    "outputs": {"output": "output"}}
    }
  ]
}
```

Save this separately as `run.json`.

```json
{"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},
 "inputs":{"input":{"type":"uint64","value":"40"}},"timeout_ms":5000}
```

Validation checks declared inventory and structural definitions without
loading producers or evaluating deployment trust/admission. It reports
`ok:true`, `structurally_valid:true`, and `outputs:null` on success.
It does not promise runtime availability or permission. Plan identity
and version select an exact declaration; they do not authenticate bytes.

```mermaid
flowchart TD
    P["Saved plan"] --> V["Passive selection and structure"]
    V --> R["Validate: structural record"]
    D["Separate typed run"] --> A["Compose: exact identity and admission"]
    V --> A
    A --> S["One staged profile and all live leases"]
    S --> M["M07 sequence / control / graph execution"]
    M --> C["Revoke scopes; release leases and instances"]
    C --> O["One bounded result record"]
```

The example repeats while the current value is less than 42, then runs
the same increment sequence as its finalizer. With input 40 it produces
43 (two completed iterations); with input 42 it produces 43 (zero).
Input 39 reaches its body limit before the condition becomes false, so
the finalizer is not entered and no output is returned. A graph may
reuse named definitions via ordered nodes with explicit input mappings;
conditional definitions name `when_true` and `when_false` sequences.
The private host predicate accepts only `equal` or `less_than` against
a typed uint64 decimal constant.

The plan limit is 65536 bytes, 12 container levels, 4096 SAX events,
32 definitions, 128 declared nodes, 256 connections, 512 declared port
and property occurrences each, and 65536 cumulative identifier bytes.
Local names have at most 63 bytes; keys at most 64 bytes. The run request
retains the single-invocation file and lexical limits. Expanded work is
bounded to depth 16, 1024 activations and 512 invocations including
predicates, with no more than 64 iterations per repetition.

Both commands append `command`, `structurally_valid`,
`completed_leaves` (completed producer leaf invocations),
`completed_iterations`, `producer_calls`, `effects_entered`,
`effects_completed` and `failure_path` to the existing outcome record.
The latter is an array of zero-based graph node positions, optionally
followed by a control child (0 predicate, 1 body/true, 2 finalizer/false)
and its sequence node. An empty path denotes a failure without a
selected node, including an exhausted repetition budget. Counts describe
returned M07 progress; they are not claims about unobserved work after
exceptions. The effect counts describe mediated host actions only.

A composition requires independent trusted plan, node and producer
admission and explicit call-site authority. The deadline covers both
document reads and execution; cleanup continues after expiry. No partial
result, implicit retry or rollback is provided. Trusted native code is
not sandboxed.

The composition parser allocation probe measures successful plan/run
parsing and injects failure at every observed allocation attempt. The
paired composition adapter probe compares setup and execution of a
bounded repetition with the equivalent direct M07 control, using common
precompiled structural graphs and local endpoints. It excludes parsing
and native module activation; separate host lifecycle measurements
cover those costs. Allocation counts and requested bytes are measured
separately from 15 alternating-order timing samples. Hosted timings are
not controlled local timing measurements.


## Representative capacity deployment (Task 096)

`invoke` and `compose` accept the exact trailing `--outcome-schema 2`
after any existing `--config PATH`. Request and plan documents remain
schema 1. Schema 2 retains the native fields and adds
`external_code_may_have_run`, `external_cleanup_unconfirmed`, and the four
transport outcome counts; a confirmed remote reply is not proof of
internal callback entry. The default executable and schema 1 remain
unchanged in behavior. See the [decision record](decisions/096-representative-integrations.md).

An opt-in, noninstalled Linux capacity host target uses the same commands.
`UE_BUILD_CAPACITY_DEPLOYMENT=ON` requires `UE_BUILD_HOST=ON`, independently
approved lowercase 64-digit `UE_CAPACITY_NATIVE_SHA256` and
`UE_CAPACITY_EXTERNAL_SHA256`, and `UE_CAPACITY_APPROVAL` (an administrator
approval identifier). Build the independent producers separately. The
approved files must be provisioned by a trusted administrator at the
fixed paths below; Task 097 covers normal provisioning and distribution.
This build does not install or approve its own outputs.

| Fixed path | Purpose |
| --- | --- |
| `/var/lib/universal-engine-capacity/libue_capacity_native.so` | Native block-count producer |
| `/var/lib/universal-engine-capacity/ue_capacity_external` | External capacity producer |
| `/var/lib/universal-engine-capacity/deployment.approval` | Independently root-controlled approval manifest |
| `/var/lib/universal-engine-capacity/receipt/capacity-receipt.txt` | Optional exact receipt target |

The manifest is exact LF text, in this order, with the approved values:
```text
schema=1
approval=APPROVAL_ID
native_sha256=NATIVE_DIGEST
external_sha256=EXTERNAL_DIGEST
receipt=off
```

The administrator independently establishes the reviewed source/build
provenance, trustworthy local mounts, loader and import closure, host
launcher, exclusive native process collection and no privileged changes
during commands. The approval identifier refers to that evidence, not
just the digests. Runtime checks require non-root matching real/effective
identities, root-owned non-group/other-writable ancestry and regular
single-link artifacts and manifest, no loader/environment override
variables, and the expected null device. Artifact SHA-256 and exact
manifest are verified before exposing the profile; current stamps and
policy are rechecked during execution, with fresh external hash at launch.
An absent, mismatched or unsupported deployment exposes no profile.
These checks do not prove safety of a compromised host or malicious
administrator. This source-built schema 1 opt-in remains Linux-only. No sandbox, privilege elevation or implicit
installation is supplied.

The optional receipt requires both build-time `UE_CAPACITY_ALLOW_RECEIPT=ON`
and `receipt=on` in the approved manifest, and an administrator-preselected
private directory owned by the current non-root user (mode 0700). It
writes at most one bounded record without overwriting existing bytes.
A failed write may leave partial bytes; no reservation, rollback or
durability is promised. Pure computation remains independently useful.

## Complete distribution binding

The standard distribution producer builds and tests the Release pair first.
The package check verifies the clean checkout, build metadata, compiler,
single-link artifacts and actual mixed output on a separate staged copy.
It rechecks both copies and only then configures `UE_BUILD_CAPACITY_PACKAGE`
with that source revision and those SHA-256 identities. The package target
compares extracted producers with the pins. Hosted tests independently
exercise the extracted bundle at the fixed OS location. Only the test
administrator provisions temporary approvals on disposable runners.

Keep source deployment and package binding mutually exclusive. Build inputs
cannot grant use on a machine. See the [prebuilt operator procedure](../docs/user-guide.md#prebuilt-capacity-deployment).
