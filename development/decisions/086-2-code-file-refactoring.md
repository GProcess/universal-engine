# Task 086.2 — Code and File Refactoring

Status: refactoring candidate, full qualification and protected integration
pending. Exact baseline main `13b2e28a888381ee50d509f61ea25adccbdf76d1`, tree
`92cb030082a0a5c83abc50ceece600ef0c544f9e`. Version 0.6.0 unchanged.
[Approved quality amendment](m08-task-plan.md#approved-v1-quality-amendment),
[086.1 findings](086-1-codebase-repository-audit.md),
[086.1 closure](https://github.com/GProcess/universal-engine/pull/85#issuecomment-8036416023).
Only evidence-led code and file refactoring; no API/ABI freeze, trust
policy change, new product domain or destructive operation.

## 1. Disposition and selected design

F002 and F003 are the concrete production duplication findings.
The alternatives were to keep duplicated checks, merge the complete
session/extension mechanisms, or share only their demonstrably equal
invariants. The narrow third alternative preserves the approved
architecture and security decisions, avoids introducing a new runtime
framework and reduces opportunities for divergent validation. The
local/HMAC, remote/TLS, native C ABI and external process adapters
retain independent ownership, trust and admission boundaries.

### Common framed transfer (F002)

[FramedEndpoint.hpp](../../include/ue/boundary/FramedEndpoint.hpp)
now defines internal templated algorithms for exact frame read/write,
send, receive and invalidation. The native local endpoint and
[RemoteFramedEndpoint](../../include/ue/instance/RemoteSession.hpp)
retain their existing classes, members, validity checks, synchronization
obligations and native owner. The algorithms receive only the existing
live endpoint, bounds, progress state and caller stop/deadline. No
virtual dispatch, heap owner, extra worker or new shared mutable
state introduced. The caller still clears output before its validity
check; remote pointer dereference follows that check. The original
ordering and outcome logic of the common algorithms is preserved:

- Refuse a structurally invalid outgoing frame before native write.
- Count confirmed progress, preserve the native ProgressKnown flag
  and fail a completed zero-byte operation without retrying forever.
- Preserve the original distinctions between empty, known interruption,
  uncertain or partial transfer, failure and end-of-stream.
- Validate the header and bounded body length before resizing; preserve
  allocation refusal, empty output on incomplete/invalid body, and
  release-store of the existing failed flag.
- Convert interrupted partial end-of-stream to protocol error as before.
  Keep actual native read/write semantics, half-close behavior and
  caller serialization independent. No added rollback or retry promise.

### Common session envelope (F002)

[SessionMessage.hpp](../../include/ue/instance/detail/SessionMessage.hpp)
holds internal encoding and decoding of the shared envelope. Each
[local session](../../include/ue/instance/LocalSession.hpp) and
[remote session](../../include/ue/instance/RemoteSession.hpp) still
supplies its own distinct protocol identity, version, grammar,
payload capacities and body bound. Their message enum and returned
view types remain unchanged. Validate exact allowed message length,
capacity, representation/semantic identity and both versions,
and return a borrowed view only over validated existing frame bytes.
The new explicit capacity check is redundant for all existing
accepted messages and rejects an inconsistent internal helper call
before copying. Retain the distinct pre/post transfer interruption
checks, outcome and error mappings, request IDs, request bounds,
authentication and policy callback order. No wire byte or version
change for accepted calls. Common helper does not grant authority.

Do not extract Invoke/ServeOne, authentication or ownership into a
general session base class just because their source contains similar
phrases. The explicit local and remote state transitions, callback
types, transport and trust context are security-sensitive; keep them
readable in their own adapters. Their narrow shared structural helpers
are the appropriate sharing boundary for this increment.

### Common scalar profile (F003)

[ScalarProfile.hpp](../../include/ue/contract/detail/ScalarProfile.hpp)
classifies only a live, already association-checked contract into
unsupported, plain scalar or protected scalar. The contract still
requires exactly one required uint64_t input named input and one
required uint64_t output named output, complete effect and authority
declarations, zero effects/requirements for plain scalar, or one
effect and at least one authority requirement for protected scalar.
The previous local named lookup is equivalent to checking the
only element and its exact name, after association validation.
Classification has no callbacks, allocation, authority or trust
decision.

[ExternalSession](../../include/ue/process/ExternalSession.hpp) and
[NativePublication](../../include/ue/extension/NativePublication.hpp)
retain their original CompareContracts(view, view) checks and distinct
mapping from external wire enum or C ABI profile number; unknown
profile remains refused. Local/remote Matches retains live binding
association checks and exact canonical contribution/contract identity
and version comparisons before accepting only the protected profile.
Nothing here equates scalar shape with compatibility or authorization.
Actual mediated invocation, effect-time grant recheck, native
publication and retirement remain independent. Existing state/error
contracts are unchanged.

```mermaid
flowchart TD
    L["Local session: HMAC and host policy"] --> M["Internal envelope validation"]
    R["Remote session: TLS and host policy"] --> M
    L --> F["Common framed transfer"]
    R --> F
    N["Native publication: C ABI and leases"] --> S["Internal scalar profile classification"]
    P["External session: wire and child admission"] --> S
    L --> S
    R --> S
    S --> A["Existing adapter-specific admission and protected invocation"]
```

## 2. File, interface and dependency disposition

Five existing implementation headers modified and two new internal
headers; no existing include path, namespace-level public type,
owner field, exported target, versioned C ABI or wire identity moved
or renamed. All seven headers together change by +238/-311 lines
before reference formatting, net -73. Explicit standard includes
added where the extracted code needs them. F007 review: the observed
PascalCase C ABI filenames are public installed paths, so keep them
until the separately approved compatibility decision in 086.5.
No justified internal rename requiring another source migration was
established; the new declarations use current naming conventions.
F008: both added detail headers are required implementation
dependencies, not new stable public API. The full stable/experimental/
internal interface classification remains 086.5.

Actual machine-assisted scan of project include directives in the
exact recovered baseline and candidate: 96/98 headers, 280/287 unique
direct include edges per including header, zero missing project
include targets and no exact header-level cycle. Non-project angle
include token inventory 84/84, no newly introduced token. This is
a lexical include graph, not a complete preprocessor or ABI proof.
The compiled four-translation-unit core and app source are untouched;
the optional local/remote/native/external dependency profiles remain.
Reverify core independence and package relocation in the full matrix.

Install.cmake already installs the include tree. Add exactly the two
new internal paths to the explicit [Package.cmake](../../cmake/Package.cmake)
SDK inventory so the independent manifest parser can verify them.
No changed distribution component or public feature selection; two
necessary implementation header additions, not an arbitrary package
expansion. Expected normal Runtime/SDK/Complete file counts 5/224/295
(previously 5/222/293); library-only SDK 224, installed header count
98. These counts are predicted from the exact list delta, not a claim
of new archived bytes. Full package gates and actual independent
outer/inner audits required. No package format, metadata generation,
core target or dependency manifest change.

## 3. New and retained tests

[BoundaryFrameConsumer.cpp](../../examples/sdk-consumer/BoundaryFrameConsumer.cpp)
retains every existing check, including the 159,488 protocol mutation
controls. Add a narrow synthetic message grammar control: valid
bytes and size equal independently assembled EncodeFrame output;
decoded type and payload equal the input; wrong session protocol,
truncation, unrecognized message type, wrong length, empty payload,
wrong semantic and representation versions and wrong representation
refused. Wrong expected sizes and undersized fixed-capacity buffer
refused without output changes. These are deterministic helper
controls, not a coverage-guided fuzzing claim. Actual native session
tests independently exercise real profile grammars, admission,
authentication, protected effect/refusal, disconnect/replay,
malformed requests, quota, concurrent operation and expiry.

### Independent targeted execution

Exact baseline recovered from previously audited GCC distribution
as in 086.1; original libue_core.a SHA-256
`f7350bdecb4872e35185e60f808b4416efb1fc86d61042fcd2c402c96682ca8b`.
Local isolated analysis VM Linux 6.18.64 x64, virtual AMD EPYC
9V74, GCC 14.2.0, CMake 3.31.6, Ninja Release C++23/C11
-O3 -DNDEBUG, warnings as errors, IPO OFF. OpenSSL headers report
3.5.7, linked runtime reports 3.5.5; this targeted observation is
not the separately qualified CI dependency identity. Compiled
seven changed/new implementation headers individually as the first
and only include with C++23 syntax-only and -Wall -Wextra
-Wpedantic -Werror: 7/7 passed. No MSVC/Clang or universal template
instantiation claimed from these probes.

A temporary independent harness imported the unchanged exact static
library and overlaid the candidate headers; used actual unchanged
SDK consumer CMake functions and fixtures. Initial local harness
configuration supplied one missing fixture argument to the
LocalTransport helper; corrected the harness to use the independent
ExternalProcess fixture as the original consumer does. This was
not a repository source failure. The seven actual targeted test
groups passed, with 16 local and 22 remote independent-process
scenario pairs (including five remote integrated cases), native
publication with independent C producer variants, external
session/process, local transport and boundary frame. Test log
SHA-256 `09732ae899e9a420a3929aa6ced346edb57d19707abd5bb85b002477ff3afefc`.
Original seven-group test summary: 7/7, 3.82 seconds; after adding
the permanent message controls, rebuilt the changed frame consumer
and reran its complete test: 1/1, mutation count 159488 and
Session message controls: OK. All other consumer inputs unchanged.
This is targeted development execution, not a full root build
or new actual packaged SDK. The full remote pre-integration gates
remain mandatory.

Locally tested pre-format blob identities:
| Path below include/ue or examples/sdk-consumer | Git blob |
| --- | --- |
| boundary/FramedEndpoint.hpp | 09c2b736d107ff34ba7e9637667508d2f17c34e9 |
| instance/LocalSession.hpp | c211bd8c92b316f936dcf25090ee8a98815cc0a9 |
| instance/RemoteSession.hpp | 2602e89e01d1b17b4e6e935b297400d64d00f50e |
| process/ExternalSession.hpp | ddb27d594d65abdd5f02b24fda87f36ce97fa6d6 |
| extension/NativePublication.hpp | ada6877e29226f0f0bf7b6586cb5e797d42f4f0f |
| instance/detail/SessionMessage.hpp | 7bc31093529fd0a07d36d020f3159e42e48d23a8 |
| contract/detail/ScalarProfile.hpp | 31cf35a96a214d5a51ad502781dce8c614593740 |
| BoundaryFrameConsumer.cpp | ffa5727435192b439d1260b9ee28b5cd52fb0172 |

All eight source blob identities matched the connector-created blobs
exactly. Reference clang-format 19.1.7 unavailable in the analysis
VM; require actual remote formatting and qualify any corrective
revision. No private local absolute paths retained.

## 4. F013 — paired performance observations

Compare baseline and candidate compiled from identical original
LocalInstanceConsumer and RemoteInstanceConsumer source (benchmark
mode, no integrated test macro), same exact library, GCC 14.2.0,
C++23 -O3 -DNDEBUG, warning-as-error, no IPO, same native dependencies
and environment as above. Both direct checked reference and engine
paths use their respective baseline/candidate common mechanisms.
Observer and children pinned to the same fixed two logical CPUs.
Each independent client/server pair checks equal fixture results
and exit codes. One warmup per profile/version/workload, seven
measured runs per combination, alternate baseline/candidate and
direct/engine order each round. 64 successful process pairs
including eight warmups and 56 measured pairs. Native session
timing interval as defined by existing consumer, no separate
unrestricted transport comparison.

| Profile / workload | Baseline min / median / max ms | Candidate min / median / max ms |
| --- | ---: | ---: |
| Local direct | 0.186345 / 1.064511 / 1.943020 | 0.846630 / 1.028939 / 1.713951 |
| Local engine | 0.651703 / 1.119022 / 1.995567 | 0.883845 / 1.068548 / 1.986443 |
| TLS direct | 87.916833 / 89.788826 / 93.018768 | 88.131535 / 89.472120 / 90.173476 |
| TLS engine | 88.838787 / 90.663886 / 92.332916 | 87.472887 / 89.816022 / 91.158894 |

Actual measured samples (ns, acquisition-round order):
| Profile/workload | Baseline | Candidate |
| --- | --- | --- |
| Local direct | 827793, 1076650, 1194654, 186345, 1035810, 1064511, 1943020 | 1438895, 931145, 1041177, 1028939, 1713951, 846630, 933979 |
| Local engine | 1119022, 651703, 1089459, 1057071, 1907116, 1995567, 1645560 | 1845726, 1986443, 1018654, 1068548, 1230107, 883845, 1032915 |
| TLS direct | 88143898, 87916833, 93018768, 90816192, 90187750, 89788826, 89088265 | 89472120, 89708037, 89480161, 90173476, 88131535, 89122013, 88787840 |
| TLS engine | 90154207, 89187189, 92332916, 91256231, 88838787, 90781046, 90663886 | 87472887, 87725580, 90457754, 91158894, 90493364, 89816022, 88768036 |

Raw timing record SHA-256
`69bbfe92d9b1545d877dacd76097f88002d8b219819cccc5288cb90dfed5e624`.
Shared virtual scheduling, particularly local variation, prevents
an attributable acceleration claim; no new regression demonstrated
by this scoped paired check. No new resource budget. The generic
Frame.hpp codec was not changed; F013's earlier generality cost is
retained, not silently declared solved. Full timing/allocation
targets on three toolchains, actual positive controls, frame and
native transfer measurements and affected resource behavior remain
required. Do not compare distinct security profiles as equivalent work.

## 5. Finding dispositions and remaining gates

| Finding | Disposition in 086.2 candidate |
| --- | --- |
| F001 | Retain exact residual Task 071 branch; permanent regression controls in 086.4 and explicit deletion approval. |
| F002 | Common frame transfer and envelope extracted; distinct security/transport/lifetime state machines retained. Full applicable requalification pending. |
| F003 | Structural scalar classifier extracted, profile-specific admission and error rules preserved. Full applicable requalification pending. |
| F004–F006 | Build, test and benchmark infrastructure refactoring remains 086.3, not bundled with security-sensitive production changes. |
| F007 | New internal declarations follow conventions; no unrelated internal rename justified, public C ABI path decision deferred to 086.5. |
| F008 | New detail headers explicitly internal; full stability inventory in 086.5. |
| F009–F010 | Global analysis/coverage/fuzz/prolonged and permanent platform-aware header checks remain 086.4. |
| F011 | SDK harness organization in 086.3; public-only onboarding and SDK experience in 089. |
| F012 | Documentation refactoring remains 089. |
| F013 | Paired before/after session evidence above; generic codec unchanged, no arbitrary optimization or SLA. Reassess actual matrix. |
| F014 | No unrelated repository cleanup; build/probe role review in 086.3. |

The full PR qualification must reopen relevant transitive G01–G05
evidence: unchanged core/library-only independence, portable/native
platform builds, actual pre-execution and effect-time refusal,
malformed data, local/remote profiles, lifetime, native publication
and external process interaction, full sanitizer/configuration/SDK
gates, paired timings and allocation controls. Audit actual five
outer/eleven inner artifacts independently with new membership and
exact changed source blobs; do not assume regenerated archive
equality. Verify exact post-main assessment or full fallback under
the active INT-01 policy. No changes to CI or required protection
settings. No release authorization.

Close 086.2 only after protected integration and applicable
qualification; 086.3 is next. Parent Task 086/G06 and remaining
G06–G10 gates stay open. No Task 071 deletion, user checkout change,
public API freeze or product version change.
