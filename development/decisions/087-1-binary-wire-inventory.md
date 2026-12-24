# Task 087.1 — Binary and Wire Inventory

Status: inventory candidate, with 087.2 policy recommendations pending
maintainer approval. No ABI, protocol, schema or release change.

Pinned integrated revision `5b17bbffb97150b0b746155327566474e7fa1664`, tree
`c5fc6d65c1f56a3f7712200e323152b87fefbc12`.
[Task 086/G06 closure](https://github.com/GProcess/universal-engine/pull/89#issuecomment-8045929060)
establishes the approved public C++ source boundary. Follow the
[approved M08 plan](m08-task-plan.md) and the existing
[ABI foundation](051-native-c-abi-foundation.md) and
[negotiation decisions](052-abi-compatibility-negotiation.md).
Do not reopen their approved semantics.

## 1. Contract separation

| Boundary | Existing contract and compatibility unit |
| --- | --- |
| C++23 SDK | Explicit public source interface families from 086.5; compatible compiler, standard library, runtime and build configuration; exact CMake package selection. No cross-toolchain C++ ABI. |
| Native C ABI | Four independently queried 1.0 interfaces, native C linkage, compatible target ABI and runtime environment, explicit ownership and lifetime. |
| Portable framing, interaction and metadata | Explicit serialized field layouts, identities, version and grammar; native layout, pointers and C++ RTTI are not wire formats. |
| Native extension points and admission profiles | Versioned semantic/native contracts; explicit association, trusted host admission, applicable platform and protection capabilities. Not interchangeable wire or C ABI layouts. |

The implemented and documented interfaces below are candidates for the
V1 binary/wire stability boundary, not experimental merely because they
are optional. No whole subsystem is declared experimental. The actual
binary compatibility envelope and evolution policy require approval and
qualification in 087.2–087.3. Unpublished implementation helpers, C++
adapter layouts and qualification fixture symbols outside declared C
entry points are not independent C ABI promises.

## 2. C ABI inventory

All four headers are installed and usable in C11 and C++23.
Preserve the PascalCase include-path decision from 086.5.
There are ten declared producer entry points, eleven function pointer
typedefs including the host effect callback, six structure types and
the uint32_t status type. The core itself does not export a producer
implementation. Optional interfaces are discovered and admitted explicitly.

| Header / independent version | Exported symbol | Corresponding public function pointer type |
| --- | --- | --- |
| Extension.h / 1.0 | ue_extension_query | ue_abi_extension_query_fn |
| Activation.h / 1.0 | ue_extension_activation_query | ue_activation_query_fn |
| Activation.h / 1.0 | ue_extension_activation_initialize | ue_activation_initialize_fn |
| Activation.h / 1.0 | ue_extension_activation_cleanup | ue_activation_cleanup_fn |
| Contribution.h / 1.0 | ue_extension_contribution_query | ue_contribution_query_fn |
| Contribution.h / 1.0 | ue_extension_contribution_describe | ue_contribution_describe_fn |
| Contribution.h / 1.0 | ue_extension_contribution_invoke | ue_contribution_invoke_fn |
| Lifetime.h / 1.0 | ue_extension_lifetime_query | ue_lifetime_query_fn |
| Lifetime.h / 1.0 | ue_extension_lifetime_deactivate | ue_lifetime_deactivate_fn |
| Lifetime.h / 1.0 | ue_extension_lifetime_release | ue_lifetime_release_fn |

The eleventh pointer type is ue_contribution_effect_fn, a host-provided
synchronous invocation-scoped callback, not an exported producer symbol.
UE_ABI_CALL is cdecl on Windows and the platform default elsewhere.
UE_ABI_API selects Windows dllexport/dllimport or GCC/Clang default
ELF visibility for exports; the two linkage definitions are mutually
exclusive. C++ declarations have extern C linkage and noexcept.
No C++ exception, native exception object, STL type or cross-runtime
allocation transfer forms part of these contracts.

### Natural layout observed on x64

Offsets, sizes and alignments are bytes. Fixed records have uint32_t
fields except the three character arrays in the contribution description.
The bridge is native pointer-dependent, not a portable fixed-width record.

| Type | Size / alignment | Field offsets |
| --- | --- | --- |
| ue_abi_status | 4 / 4 | uint32_t alias |
| ue_abi_extension_descriptor | 12 / 4 | struct_size 0; abi_major 4; abi_minor 8 |
| ue_activation_descriptor | 12 / 4 | struct_size 0; abi_major 4; abi_minor 8 |
| ue_contribution_query_result | 16 / 4 | struct_size 0; abi_major 4; abi_minor 8; count 12 |
| ue_contribution_description | 416 / 4 | struct_size 0; profile 4; version_major/minor/patch 8/12/16; contract_major/minor/patch 20/24/28; id 32; kind 160; contract_id 288 (each char array 128 bytes) |
| ue_contribution_effect_bridge | 16 / 8 | context 0; perform 8 |
| ue_lifetime_descriptor | 16 / 4 | struct_size 0; abi_major 4; abi_minor 8; flags 12 |

The five descriptor/result size macros respectively establish
12, 12, 16, 416 and 16 bytes. No packing override, arbitrary address
validation, or implicit structure tail interpretation. Caller provides
valid naturally aligned live storage and truthful capacities.

Status values: UE_ABI_OK 0, INVALID_ARGUMENT 1,
INCOMPATIBLE_VERSION 2, INSUFFICIENT_CAPACITY 3,
RESOURCE_EXHAUSTED 4 and INTERNAL_ERROR 5 (all UE_ABI_ prefixed).
Unknown nonzero status is failure. Contribution count is bounded at
64; scalar size eight bytes; scalar and protected scalar profiles are
1 and 2, respectively. The lifetime module-release-eligible flag is
1; unknown flags are invalid. Eligibility is not confirmation of OS
unload or proof that arbitrary references have ceased to exist.

### Ownership, negotiation and lifecycle

- Base query: synchronous caller-owned descriptor, no pointer
  retention or execution authority. Query the sole implemented version
  exactly; explicit capacity, returned size/version and unchanged
  failure output. The C++ Compatibility.hpp adapter rejects null
  queries, skips unknown preferences, calls a known version at most
  once and preserves failure phase/raw status. Only a genuine explicit
  compatibility refusal could permit a different implemented contract.
  Malformed successful responses and modified failure outputs are not
  fallbacks. At present there is no second known ABI version.
- Activation: separate query does not create an instance. Initialize
  receives a caller-owned output initially null; producer owns instance
  memory and returns partial state for exactly one cleanup after a failed
  initialization (including null). Cleanup is not rollback and failure
  is terminal. Do not clean up successful activation through this path.
- Contribution: query/describe an exact active instance without invoking
  behavior or implicitly publishing it. Valid failed outputs remain
  unchanged. Invoke receives scalar by value, caller-owned output and
  written count initially zero; success writes/reports eight bytes.
  Protected scalar bridge ordinal zero refers to the host-selected
  effect; response unchanged on failure. Effect-free profile uses a
  null bridge. Borrowed pointers and callbacks cannot escape invocation
  or be used asynchronously. A failure is not proof of no side effects.
- Lifetime: exact quiescing instance; deactivate synchronously drains
  producer work and unregisters producer callbacks; successful
  deactivation does not free memory. Release only after successful
  deactivation with producer allocator. Release failure is terminal,
  never retry; successful release invalidates the instance. Host must
  preserve live leases and quiescence. No automatic trust, authority,
  module release or cross-runtime free follows from negotiation.

See [native C ABI](../../docs/native-c-abi.md),
[negotiation](../../docs/abi-compatibility.md),
[activation](../../docs/extension-activation.md),
[publication](../../docs/extension-publication.md),
[lifetime](../../docs/extension-lifetime.md) and
[replacement](../../docs/extension-replacement.md).

## 3. Wire and schema inventory

| Format / version | Existing byte contract and refusal boundary |
| --- | --- |
| UEBF framing 1.0 | 12-byte header: magic UEBF (4), major (2), minor (2), body length (4). Body prefix 28 bytes: two 16-bit ID lengths and two independent three-component uint32 versions; canonical ID bytes (each at most 255), then payload. Big-endian, no padding. Body limit 34 bytes through 16 MiB, default 1 MiB. Exactly one complete frame; reject unknown framing version, length mismatch or invalid identities before use. |
| Reserved representations 1.0.0 | ue.boundary.bytes, ue.boundary.utf8, ue.boundary.uint64_be. UTF-8 scalar validity and exact eight-byte big-endian scalar are explicit validation operations, not automatic on structural decode. Native association not reconstructed from metadata. |
| ue.process.interaction 1.0.0 | UEBF/bytes 1.0.0, body limit 32768. Envelope kind (1) and request (8), payload. Hello 1, Catalog 2, Invoke 3, Effect 4, EffectReply 5, Result 6, Failure 7. Catalog count uint16, 1–64; each description 409 bytes: profile byte, version and contract version (12 each), three canonical zero-padded 128-byte ID fields. Invoke payload 10 bytes (ordinal uint16 plus scalar); effect/reply/result/failure eight bytes; failure codes 1–3. Exact grammar, identity/version and session direction/sequence/admission enforced separately. |
| ue.resource.read_request / ue.resource.read_reply 1.0.0 | UEBF/bytes 1.0.0, body limit 4224. Three nonzero uint64 scoped labels (session/resource/request) total 24 bytes. Request adds uint32 count 1–4096. Reply adds 0–4096 bytes; exact request identity and no more than requested bytes required. Returned view borrows live storage. Labels convey no authority. |
| UEIP local publication 1.0 | Exact 80 bytes: UEIP (4), major/minor uint16 (1/0), logical and incarnation ID (32 each), PID uint64 big-endian. Public descriptor only; exact version/size, valid nonzero identity and PID; no secret or grant. |
| ue.instance.local 1.0.0 | UEBF/bytes 1.0.0, body 1024. One kind byte: Hello 1 (32-byte nonce), Challenge 2 (64), Proof 3 and Finish 4 (32 each); Invoke/Result 5/6 (16), Refused/Uncertain 7/8 (8). Native HMAC-SHA-256 proof transcript binds domain, both 72-byte descriptors, fresh nonces, exact 409-byte contribution description, quota and role. Maximum 64 requests and 60-second monotonic session bound. Exact current admission; no replay or automatic fallback. |
| ue.instance.remote 1.0.0 | UEBF/bytes 1.0.0, body 1024, optional mutual certificate-verified TLS 1.3 and expected SHA-256 pin. Each identity 96 bytes (logical/incarnation/certificate 32 each); Hello 1, Challenge 2, Finish 4 each carry negotiation 605 bytes (two identities, 409-byte description, uint32 quota), Invoke/Result 5/6 carry 16 and Refused/Uncertain 7/8 carry 8. Kind 3 unsupported in remote profile. Same finite request and session bounds; no automatic reconnect/replay/downgrade. |
| ue.interaction.framed 1.0.0 | Separate extension-provided interaction profile: 14-byte header, byte version 1, direction 1 request/2 reply, uint64 correlation and uint32 payload length both little-endian. Maximum payload 65536. Provider chooses payload coding subject to exact trusted host checks. This is not UEBF or a universal codec. |
| Extension declaration schema 1 / 2 | Ordered newline-terminated textual fields schema, id, version, abi, sha256. Schema 1 limit 1024 bytes; schema 2 limit 8192 and adds dependencies count and dep records (at most 16), required/optional and exact or half-open version range. Canonical ID at most 255, 1–8 distinct ABI version pairs, nonzero ABI major, lowercase 64-digit SHA-256. Reject unsupported schema, malformed fields, duplicate/invalid dependencies and trailing data. Metadata is not authentication or permission. |

Except for the separately specified extension-provided interaction
frame and textual declaration schema, multi-byte integers in these
wire profiles are big-endian. Native C scalar fields are native ABI
objects, not wire encodings. Structural validity, exact versions,
authentication, admission and effect-time authorization are distinct.
Malformed/truncated data, unknown profiles and unsupported protections
must retain existing fail-closed semantics. No parser success confers
authority, restores an invalid session or proves a retry safe.
No serialization of pointers, arbitrary C++ types or native handles.

Canonical references:
[framing](../../docs/boundary-representation.md),
[external sessions](../../docs/external-session.md),
[resource control](../../docs/resource-control.md),
[local interaction](../../docs/local-multi-instance.md),
[remote interaction](../../docs/remote-distributed-interaction.md),
[extension interaction](../../docs/extension-provided-interaction.md),
[metadata](../../docs/extension-discovery.md) and
[dependencies](../../docs/extension-dependencies.md).

Versioned native extension contracts ue.loader.artifact,
ue.executor.deferred and ue.authority.restrict are all 1.0.0 and
require exact current semantic/native associations. The
ue.interaction.framed native contract is separately versioned even
though it checks the byte frame above. Loading package bytes and
provider payloads are opaque to their respective host admission
contracts, not a new common serialization format. Existing
isolation admission, LinuxNative/WindowsLpac and LinuxRead/WindowsRead
profiles use 1.0.0 with platform-specific capability/evidence checks.
A version match cannot establish unavailable native isolation.
Do not declare arbitrary future formats or versioned user-defined
representations compatible by default.

## 4. Compatibility envelope and actual inventory checks

Qualified baseline platforms are Windows x64 MSVC and Linux x64
GCC/Clang in the tested native environments, Debug/Release and
applicable independent SDK profiles. The 086.4 and 086.5 receipts
establish actual existing regressions, not a new mixed-compiler,
cross-OS, arbitrary runtime, architecture or packing matrix.
The optional remote profile requires a compatible OpenSSL >= 3.0
installation and its qualified native/TLS capabilities. Native C
producer/consumer linkage still requires compatible target ABI,
runtime dependencies, architecture and loader environment. No claim
that arbitrary independently compiled C++ libraries are interchangeable.
No native binaries are portable between Windows and Linux.

New inventory evidence uses the original audited 086.5 corrected
GCC library-only artifact 17799062746, outer SHA-256
`2c68205bb74883ee1e551f8381392118e9cc7e3ce8db1b5cccfb7eea044a7cf6`,
inner SDK SHA-256
`723fd4f61b81081c873658ba056c8dd1126c590dd7fcbbf0e74871387b52d4b2`.
Rechecked actual outer CRC and digests, 98 extracted header
path/blob pairs (supplemental ordered FNV-1a faff6694; not cryptographic
proof) against current main inventory; all 17 relevant header and
three producer source Git blob IDs individually match the pinned
tree below. These are original tested PR bytes retained under the
approved INT-01 exact-tree policy, not newly generated main artifacts.

- C11 layout/signature probe SHA-256
  `2bfa648011da41dd202938c0d7c21e743e5537bd18d6e0254b4dfceaf3deeebc`.
  Strict warnings-as-errors GCC 14.2.0 and Clang 17.0.0 native
  Linux x64 compile/link/run passed. Asserted every listed
  size/alignment/offset, six status values and all ten function
  declarations against their pointer typedefs using C generic selection.
- C++23 equivalent probe SHA-256
  `2210ef63de05626d27216fa029296543a64e6c6fafeac608f6cf7b75b4186491`.
  Same GNU and Clang strict native compile/link/run passed,
  using compiler type identity for the noexcept pointer declarations.
- Both sources also compiled with Clang 17 targeting
  x86_64-pc-windows-msvc, freestanding, strict warnings-as-errors;
  actual x86-64 COFF objects produced. This checks the target layout
  and declaration compatibility in that compiler, not a Windows
  executable run, MSVC toolset proof or Windows DLL export audit.
- Independently rebuilt delivered NativePublicationProducer.c with
  GCC and Clang, C11, strict warnings, shared/PIC, hidden default
  visibility and UE_ABI_EXPORT_EXTENSION plus UE_TEST_LIFETIME.
  Both ELF64 x86-64 little-endian modules have exactly the ten
  declared dynamic defined symbols in section 2; no additional
  exported definitions in this fixture. Actual sorted name list
  SHA-256 `2e9295178d11f64c5e8c90830df6f008c3e61571dd35b588494e68488d877fc8`.
  These modules were inspected, not loaded or invoked in this
  inventory pass. Executable producer/consumer and native Windows
  qualification belong to 087.3; no general cross-toolchain claim.

Exact source anchors:

| Path | Git blob |
| --- | --- |
| `include/ue/abi/Extension.h` | `402f26cb3c6fe2687c7156d4fd5cdc193ba1280e` |
| `include/ue/abi/Activation.h` | `6b5d8db60f61449e73870709faa4da9303ac1946` |
| `include/ue/abi/Contribution.h` | `16e37f5b76ac661a6498865e359c957546fb05dc` |
| `include/ue/abi/Lifetime.h` | `d28c47956340dc567e0ab92b2def53c13c985680` |
| `include/ue/abi/Compatibility.hpp` | `e5115541ce432b62635e6b341ef4fc5492800514` |
| `include/ue/boundary/Frame.hpp` | `cc3443bd7a93658f0fee747f5a8fd0e27c445d02` |
| `include/ue/process/ExternalProtocol.hpp` | `70133b833875728aea24aecb4868c2745ff89705` |
| `include/ue/resource/ReadProtocol.hpp` | `799656297497a8aff690b044f61da02d1bd1601e` |
| `include/ue/instance/LocalInstance.hpp` | `bae1b32b6877250ef803ed2274b786207a6c6551` |
| `include/ue/instance/LocalSession.hpp` | `24b19da587e54deccc02c80d96579209f2be8a9f` |
| `include/ue/instance/RemoteSession.hpp` | `0e3ce45de0197ebc7a5e1df658c8f357d96f5407` |
| `include/ue/instance/detail/SessionMessage.hpp` | `741a7ea121d6bf94fab3afe63df12d908beefd0a` |
| `include/ue/extension/Metadata.hpp` | `6fbdc0d690547cd8309ba509e218447b4e8b1a5f` |
| `include/ue/extension/ExtensionInteraction.hpp` | `91229cc2ab76393223c8f934275f8e8ce77c3a90` |
| `include/ue/extension/ExtensionLoading.hpp` | `c5a9741865f56e329adeb1fb7492c3c391874364` |
| `include/ue/extension/ExtensionExecution.hpp` | `059c8e2c53470ddb5550ef9d47c8142222e327ff` |
| `include/ue/extension/ExtensionAuthority.hpp` | `27e2bca3dbed1454b69a02bf21b893989ab36493` |
| `examples/sdk-consumer/NativeAbiProducer.c` | `f7590eedb9ea50c5db40eeba8b1071a43bbd92e5` |
| `examples/sdk-consumer/NativeActivationProducer.c` | `d60785b0279f7f46445feef3ff6ab0515f4138dc` |
| `examples/sdk-consumer/NativePublicationProducer.c` | `f35529634c2e1e538f9e85af36f75eff07fc7d66` |

## 5. Residual qualification and proposed 087.2 decisions

087.1 is an inventory gate, not a V1 binary freeze. No demonstrated
source correction is necessary to record the current contracts.
Existing coverage of base query, activation, publication, lifetime,
replacement, external sessions, native protection and local/remote
interaction remains mandatory. In particular 087.3 must execute
independent positive/refusal producer/consumer cases, cover all
declared fixed layouts and the native bridge on actual supported
toolchains, establish actual export sets for the applicable complete
fixture, and test exact protocol/schema identities, unknown versions,
malformed fields, bounded resource behavior and terminal failures.
Use existing installed examples and negative controls wherever they
already establish the applicable guarantee; do not duplicate them
merely to increase test count. A new compatibility claim requires
matching executable evidence. Do not treat the inventory probes as
an executable interoperation matrix.

The following recommendations are proposals for the required material
approval round in 087.2, not decisions already authorized:

| ID | Recommendation | Alternative and tradeoff |
| --- | --- | --- |
| ABI-087-01 | Freeze the four documented C ABI 1.0 contracts for V1 within an explicitly qualified compatible native target/environment. Treat the base, activation, contribution and lifetime versions independently; keep C++ source compatibility and C ABI separate. No automatic compatibility of different product builds merely because their release number matches. Test the actual supported Windows MSVC and Linux GCC/Clang envelope; only claim additional mixed compiler combinations after actual independent qualification. | Broader cross-compiler/runtime or architecture promise would require additional platform and executable evidence and cannot be inferred from C syntax or layout. |
| ABI-087-02 | Preserve exact currently implemented frame/profile/schema identities and grammar as the V1 supported versions. New incompatible wire/ABI layouts use explicit separately versioned contracts; additive evolution is opt-in and requires its own compatible-prefix/size and semantic checks. Only explicit compatible-version selection may choose another implemented version. Never reinterpret unknown versions, downgrade trust, hide malformed responses or retry potentially executed effects. | Automatic acceptance of newer minor versions or implicit protocol conversion reduces explicitness and is unsupported by existing validators. |
| ABI-087-03 | Apply the already approved product SemVer policy to declared source and binary/wire commitments; document a replacement, migration steps and deprecation notice before removing a supported contract in a major release. Keep supported old contract paths functional during the compatible transition, with explicit version selection and independently tested old/new cases. No fixed support duration or promise of universal backward compatibility. Security corrections must fail closed and be disclosed; no unsafe legacy fallback. No guarantee that pre-1.0 experimental historical builds interoperate. | Immediate removal within a compatible release or indefinite support of every historical format conflicts with the approved stable-contract boundary or adds unqualified maintenance obligations. |

After 087.1 qualification, obtain the applicable explicit approval
before implementing new policy in 087.2. G07 and parent Task 087 remain
open until all three sub-gates close. No new release or workflow change.

## Qualified closure and policy approval

[087.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/90#issuecomment-8046143536).
The maintainer subsequently approved ABI-087-01–03. Continue the
[combined policy and executable qualification](087-2-3-compatibility-qualification.md).
The original proposals above are retained as decision context.
