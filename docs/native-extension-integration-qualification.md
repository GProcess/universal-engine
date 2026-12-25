# Native Extension and Integration Qualification

> **Historical context:** This record documents M05 at its original qualification stage.
> Version statements, results and limitations below describe that historical stage, not the current release.
> For current status, see the [roadmap](roadmap.md).

Task 060 closes the approved M05 scope after candidate-specific evidence is
recorded. Development candidate: 0.4.0. Official publication is separately
authorized. The product version does not advance the individual technical
ABI versions.

## Representative interactions

```mermaid
flowchart TD
    M["Text declarations and host observations"] --> P["Trust and dependency plan"]
    P --> L["Protected artifact and C ABI negotiation"]
    L --> A["Prerequisite-first activation"]
    A --> C["Coherent publication"]
    C --> I["M03 binding and protected invocation"]
    I --> Q["Quiescence and reverse retirement"]
    M --> S["Autonomous generation preparation"]
    S --> K["Private compatible candidate"]
    K --> B["Coherent cutover"]
    B --> R["Old lease drainage and retirement"]
```

The existing native replacement test and independently built C11 producers
are extended with an integrated dependency scenario. The declaration parser
takes text and fixture digests calculated from actual producer files by the
run script. A separately parsed observation models the host evidence contract;
it is not independent publisher identity verification. Missing, incompatible
and cyclic dependencies are refused before loading. An unsupported ABI,
missing environment policy, wrong artifact digest and absent current trust
refuse before a native attempt, as checked by failure phase and the retained
attempt counter. Native load and ABI negotiation then use the resolved
prerequisite order. Activation of the dependent before its prerequisite and
publication before activation are refused. The dependent publishes its
complete batch; a tracked lease binds a protected contribution to a typed
host effect. Missing grants and wrong evidence refuse without producer
invocation. The valid invocation has an exact output and effect count.
Withdrawal of a prerequisite with a live dependent fails; quiescence of
the dependent withdraws its batch, invalidates operational use of the old
binding and delays retirement while its lease lives. Both instances retire
in reverse dependency order, with module references retained by policy.

The autonomous replacement scenario also starts with parsed text declarations
for the two versions. It uses independent generation contexts and a private
candidate, not replacement of the dependency graph. Existing tests verify
wrong identities and digests, absent authorization, incompatible keys and
contracts, callback exclusion, old leases, stale bindings and effect
mappings, new explicit grants, deferred retirement and producer failure
after cutover. The original and candidate produce distinct observable
results. No arbitrary native state migration is attempted.

## Exit criteria and evidence mapping

The preceding task PRs establish historical evidence. The Task 060 PR
records current revision-specific workflow receipts, test results,
benchmark samples, archive hashes and any outstanding gates. This
table is a qualification map, not a claim of passing new runs.

| M05 exit criterion | Relevant contracts and executable evidence |
| --- | --- |
| Independently built native extensions | [C ABI](native-c-abi.md), [loader](native-extension-loading.md), native ABI/loader and replacement consumers; installed SDK and mixed C/C++ toolchains |
| Documented versioned C ABI | [Negotiation](abi-compatibility.md), C11/C++23 layout checks and separate activation/contribution/lifetime descriptors; ABI negotiation tests |
| Explicit ownership and release | [Lifetime](extension-lifetime.md), ABI ownership tests, activation cleanup, lease limit, retained references, producer release and uncertain failure tests |
| Trust before execution | [Discovery and trust](extension-discovery.md), discovery, loader and integrated negative tests; native loader markers and retained-attempt evidence |
| Invalid dependencies and incompatible interfaces rejected | [Dependencies](extension-dependencies.md), dependency resolution, ABI negotiation and replacement tests; integrated missing/version/cycle/unsupported ABI refusals |
| No partial operational publication | [Activation](extension-activation.md), [publication](extension-publication.md), malformed producer and allocation-failure cases; integrated inactive and unauthorized publication |
| Representative replacement | [Replacement](extension-replacement.md), independent original/new behavior, exact compatible cutover and old generation failure isolation |
| Unsafe unloading prevented | Lifetime and replacement tests, tracked leases, callback exclusion, untracked borrow retention and explicit unload attestation; refusal or retained reference when not established |
| No untrusted execution without effective confinement | Discovery and loader trust/environment denial paths and integrated refusals; this native adapter provides no sandbox and does not authorize untrusted native code |

Historical implementation PRs: [43](https://github.com/GProcess/universal-engine/pull/43),
[44](https://github.com/GProcess/universal-engine/pull/44),
[45](https://github.com/GProcess/universal-engine/pull/45),
[46](https://github.com/GProcess/universal-engine/pull/46),
[47](https://github.com/GProcess/universal-engine/pull/47),
[48](https://github.com/GProcess/universal-engine/pull/48),
[49](https://github.com/GProcess/universal-engine/pull/49),
[50](https://github.com/GProcess/universal-engine/pull/50) and
[51](https://github.com/GProcess/universal-engine/pull/51).
These are preceding revisions, not substitute evidence for the 0.4.0 candidate.

## Matrix and resource measurements

The established full qualification matrix remains in force: Windows x64
MSVC, glibc Linux x64 GCC and Clang, Debug/Release, optional builds,
sanitizers, installed SDK, separate Release allocation and timing programs,
normal distributions and applicable library-only SDKs. The Qualification
workflow additionally builds and runs the native replacement consumer
on Linux with GCC C++/Clang C and Clang C++/GCC C. This tests compatible
platform C ABI boundaries, not C++ object compatibility across compilers.
MSVC Windows remains its own qualified toolchain; no other Windows
compiler pairing is claimed. Mixed tests use a separate build directory.

Re-run the existing paired phase-specific reference workloads for metadata
and dependency planning, loading, activation, publication, invocation,
cutover and removal at the candidate revision. This preserves separately
measured setup and operation boundaries rather than adding an aggregate
time that mixes non-equivalent stages. The existing allocation-failure
injection, positive controls and retained-attempt/byte limit tests remain
part of the regression. No new production mechanism needs a new benchmark
reference. Shared runner timings are observations; local MSVC qualification
remains a separate release prerequisite. Sanitizer coverage is not proof
of race freedom or universal memory safety.

The integrated scenario is included in ue.native_replacement and the
installed SDK native replacement run target; it does not add a CTest
inventory entry. The marker assertion reports the additional scenario
explicitly. Benchmarks continue to measure the existing phase-specific
workloads. Independent archive audits and exact clean revision provenance
are required before and after integration.

## Limits and release status

M05 supports trusted native code under explicit host environment policy,
not arbitrary native isolation. Platform loader reference release is
not proof of physical unmapping. The initial scalar contribution ABI and
autonomous two-generation replacement are bounded profiles; general
state migration, graph replacement and universal binary interoperability
are outside this milestone. No mandatory runtime dependency was added.

The official release requires the separately qualified local environment,
original audited normal distribution artifacts, exact release inventory,
English release notes and explicit maintainer approval. Successful CI
does not by itself publish a release.
