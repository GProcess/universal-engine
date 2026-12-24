# Task 086.5 — Public API and Contract Stabilization

Status: API-0865-01–03 approved; qualified and closed.
Pinned integrated base `4fda110cd20a21999861e3c6f1209683f1a94823`, tree
`ab1e972db349b0a22ccc3831654eee2a8db1f7e2`.

[Approved M08 plan](m08-task-plan.md),
[findings ledger](086-1-codebase-repository-audit.md),
[086.4 exact-main closure](https://github.com/GProcess/universal-engine/pull/88#issuecomment-8044670011).
F007/F008 are addressed by the approved candidate; qualified closure
remains pending. No new release, dependency, package membership or
native contract change.

## Installed header inventory

The complete untruncated pinned Git tree and independently audited
SDK distributions contain 98 installed headers: 94 C++ headers
(including ten physical detail headers) and four C ABI headers.
The current installed SDK includes all of them. The 084 platform and
086.4 standalone compilation evidence remains applicable to the exact
base; it is not a new symbol-level stability audit.

The following is an exact path inventory with approved *review scopes*,
not an assertion that all declarations in a public-looking header
are stable. Remote candidates require the already qualified optional
Windows/Linux OpenSSL profile. Other platform restrictions remain
governed by their existing contracts. The C ABI header paths are in
scope for the naming decision; binary/wire contract stabilization
continues in 087.

| Installed path | Proposed review scope | Exact source blob |
| --- | --- | --- |
| `ue/abi/Activation.h` | C ABI — 087 | `6b5d8db60f61449e73870709faa4da9303ac1946` |
| `ue/abi/Compatibility.hpp` | C++ candidate | `e5115541ce432b62635e6b341ef4fc5492800514` |
| `ue/abi/Contribution.h` | C ABI — 087 | `16e37f5b76ac661a6498865e359c957546fb05dc` |
| `ue/abi/Extension.h` | C ABI — 087 | `402f26cb3c6fe2687c7156d4fd5cdc193ba1280e` |
| `ue/abi/Lifetime.h` | C ABI — 087 | `d28c47956340dc567e0ab92b2def53c13c985680` |
| `ue/authority/AuthorityGrant.hpp` | C++ candidate | `5b306997bbe1551b3aa801a7f8a321d8eae6e88f` |
| `ue/authority/EffectBindings.hpp` | C++ candidate | `39ea871888670119f2da57c7c05699498e9fe78c` |
| `ue/authority/FileReadAccess.hpp` | C++ candidate | `bd126d60aafb754a8843e13b7c26a327497c6bd9` |
| `ue/authority/ProtectedOperation.hpp` | C++ candidate | `f6234a00bf3f99e9ab5c4c7f3820689674e193bd` |
| `ue/boundary/Frame.hpp` | C++ candidate | `cc3443bd7a93658f0fee747f5a8fd0e27c445d02` |
| `ue/boundary/FramedEndpoint.hpp` | C++ candidate | `8343c3a23c713109be6852d68384c78a01bc4722` |
| `ue/boundary/LocalEndpoint.hpp` | C++ candidate | `11b3cde6e298571812cdb5ec192b75111fd3b720` |
| `ue/composition/CompositionDefinition.hpp` | C++ candidate | `5c03d672046485f752b02a8659bb4c4791ac4965` |
| `ue/composition/ControlPlan.hpp` | C++ candidate | `086e08f90a24e2eeb215b696f9630aa97dfc7d9d` |
| `ue/composition/RecursiveExecution.hpp` | C++ candidate | `7faf026ec9daddadb07b0301217eb07ec13558cb` |
| `ue/composition/SequencePlan.hpp` | C++ candidate | `915108b012539c5b08ea2f32b58aabbf56f4254b` |
| `ue/contract/ArgumentValidation.hpp` | C++ candidate | `5c584dd9e59e6796d66cda088433b1fa9333fdb1` |
| `ue/contract/ContractCompatibility.hpp` | C++ candidate | `99ce620dc187007984f591a3f93454d89e428b45` |
| `ue/contract/ContractConditions.hpp` | C++ candidate | `2c900c7d72446d363ecdd7071431c0e0f2f5cb4e` |
| `ue/contract/ContractDeclarations.hpp` | C++ candidate | `3a4b29b832ca54deb4b7d8864fd34713067a4fe1` |
| `ue/contract/ContractDescriptor.hpp` | C++ candidate | `c874e1ec365bca7408fef17a2b4818c28803bce8` |
| `ue/contract/ContractSignature.hpp` | C++ candidate | `36a777c3b3fa45a898059bbfa0bb213f76a377d9` |
| `ue/contract/ContractView.hpp` | C++ candidate | `7853515967bbebf46a194b0db5a032e35627123b` |
| `ue/contract/detail/ScalarProfile.hpp` | Internal | `672c84276074740f74adeebc9baf68b4ec5ea728` |
| `ue/contract/InformationRequirement.hpp` | C++ candidate | `d926c9b5386d042899722d345c1526ab2549c455` |
| `ue/contributions/ContributionBinding.hpp` | C++ candidate | `2709650d0ca3afee9ad1513a9ec60317ea801cba` |
| `ue/contributions/ContributionCatalog.hpp` | C++ candidate | `7d6cee5199e24d369501b9226ca03dc14e99d992` |
| `ue/contributions/ContributionDescriptor.hpp` | C++ candidate | `b05027f447da31e2ab09b84aee2b083a3dd83190` |
| `ue/contributions/ContributionQuery.hpp` | C++ candidate | `2fe91e6f271eb2e3bbf90bfc43d49abb9593798a` |
| `ue/contributions/ContributionResolution.hpp` | C++ candidate | `f415ee71876d6da981129893770637a173c23ee1` |
| `ue/contributions/ContributionView.hpp` | C++ candidate | `8e5a97187de02095065ed970d146d246a17d62ce` |
| `ue/execution/ByteStream.hpp` | C++ candidate | `8399d41335b7287623327bd2ad7825a3ac5a33e2` |
| `ue/execution/Cancellation.hpp` | C++ candidate | `975a2588d247c9680d8cf81493c794d1394f4c5e` |
| `ue/execution/Completion.hpp` | C++ candidate | `53019aef1e853b8d9124af3a7bfe12ed2527b8d5` |
| `ue/execution/ConditionWait.hpp` | C++ candidate | `5640a8709761a503be1d840793256026cd19eda0` |
| `ue/execution/EventSource.hpp` | C++ candidate | `cab7318c83669b1ebb946cf94a18e6953a253929` |
| `ue/execution/ExecutionContextView.hpp` | C++ candidate | `24f91b824aa481e5d0c2d65ac283b450a313f36a` |
| `ue/execution/ExecutionLifecycle.hpp` | C++ candidate | `480f290a05b07f7062d806f6f819e28d351cd79c` |
| `ue/execution/ExecutionWorker.hpp` | C++ candidate | `b9150eac509a0c54d4885932825ba3daad566bb3` |
| `ue/execution/FlowControl.hpp` | C++ candidate | `9aef2a413d480b81f132b02c4878e04bc0afedde` |
| `ue/execution/MessageChannel.hpp` | C++ candidate | `3bb776c0f281cde9e26fed2d5425cf59b4ffc1b2` |
| `ue/execution/Temporal.hpp` | C++ candidate | `20cb15d662a31a530d5c77bd626fdcf24be80bcd` |
| `ue/extension/Activation.hpp` | C++ candidate | `9f69743c645827041cd3727a5a4c2ce002251c1e` |
| `ue/extension/Dependencies.hpp` | C++ candidate | `49ace9c7b9866d93b1ce7227dcb84d6e4e7e03e6` |
| `ue/extension/detail/NativeLoaderLinux.hpp` | Internal | `cf90585c0842e9c6fa782fee9bc1e1768671898d` |
| `ue/extension/detail/NativeLoaderWindows.hpp` | Internal | `7cd382014de34101a6cc2010f39d8215bbc3bc9d` |
| `ue/extension/ExtensionAuthority.hpp` | C++ candidate | `27e2bca3dbed1454b69a02bf21b893989ab36493` |
| `ue/extension/ExtensionExecution.hpp` | C++ candidate | `059c8e2c53470ddb5550ef9d47c8142222e327ff` |
| `ue/extension/ExtensionInteraction.hpp` | C++ candidate | `91229cc2ab76393223c8f934275f8e8ce77c3a90` |
| `ue/extension/ExtensionLoading.hpp` | C++ candidate | `c5a9741865f56e329adeb1fb7492c3c391874364` |
| `ue/extension/ExtensionPoints.hpp` | C++ candidate | `deb5085079e9f0180356579413341b93b5fd0584` |
| `ue/extension/Metadata.hpp` | C++ candidate | `6fbdc0d690547cd8309ba509e218447b4e8b1a5f` |
| `ue/extension/NativeLifetime.hpp` | C++ candidate | `f976b0399425b41af3e0cc6d695f66800e397365` |
| `ue/extension/NativeLoader.hpp` | C++ candidate | `dcbdae7268a7710a22973372b7dedc3baa57c24c` |
| `ue/extension/NativeLoadTypes.hpp` | C++ candidate | `bbe3b920bc3bf3f8bfbd0ba012e27d8f95f4c81b` |
| `ue/extension/NativePublication.hpp` | C++ candidate | `ada6877e29226f0f0bf7b6586cb5e797d42f4f0f` |
| `ue/extension/NativeReplacement.hpp` | C++ candidate | `c8b9d6db7c758f805dd4631643fa1a3fb375c243` |
| `ue/extension/Trust.hpp` | C++ candidate | `2635fba8488e591fc2bfd6a6459f1fee12b6c417` |
| `ue/foundation/Error.hpp` | C++ candidate | `546b9eb0f17a1742dc5477360d396e23e9e164c1` |
| `ue/foundation/Result.hpp` | C++ candidate | `471126fccd1acaa1144d3c4d8881d91edb6aadd2` |
| `ue/information/Compatibility.hpp` | C++ candidate | `07aca7f5ea7d2120eaafda227f6aee81b54d8b09` |
| `ue/information/ConversionChain.hpp` | C++ candidate | `b7fc718a999c177e699549752d8e4f3b2eb71882` |
| `ue/information/ConversionDescriptor.hpp` | C++ candidate | `cc7d3f460dc26285ba23bba8c43e75446eca3861` |
| `ue/information/ConversionPolicy.hpp` | C++ candidate | `f6f769f1c3c76294e8bc40cf346666df357a34cb` |
| `ue/information/Descriptor.hpp` | C++ candidate | `c91ce98cac9e01da62c7158382894c45791c684d` |
| `ue/information/Identity.hpp` | C++ candidate | `b4986779435f97b99abb9840a9a9fff22a836fda` |
| `ue/information/MutableValueView.hpp` | C++ candidate | `b247b4fb67e456de47590af28478878502402837` |
| `ue/information/NativeConversion.hpp` | C++ candidate | `4a1a35aff5b82c0cf69edbafe89d570d5f8fdd9d` |
| `ue/information/NativeRepresentation.hpp` | C++ candidate | `3d5585deb6b3bd66c632695280dd3f3a78508e29` |
| `ue/information/SemanticValue.hpp` | C++ candidate | `30a2b96fea97370921415051db580ed2d57aec98` |
| `ue/information/Value.hpp` | C++ candidate | `6445a17e9b10a9200229f56c0ae1705612b2c0c7` |
| `ue/information/ValueView.hpp` | C++ candidate | `ce674b09c9c80a5110e180862d824f88be48508c` |
| `ue/instance/detail/RemoteTls.hpp` | Internal | `928f90ea0e4b6ff1ad02b0ab2b7ca52dc911aafc` |
| `ue/instance/detail/SessionMessage.hpp` | Internal | `741a7ea121d6bf94fab3afe63df12d908beefd0a` |
| `ue/instance/LocalInstance.hpp` | C++ candidate | `bae1b32b6877250ef803ed2274b786207a6c6551` |
| `ue/instance/LocalSession.hpp` | C++ candidate | `24b19da587e54deccc02c80d96579209f2be8a9f` |
| `ue/instance/RemoteEndpoint.hpp` | C++ candidate — remote | `43656148fd3d865fd549224fc792ee14835846d6` |
| `ue/instance/RemoteSession.hpp` | C++ candidate — remote | `0e3ce45de0197ebc7a5e1df658c8f357d96f5407` |
| `ue/invocation/Invocation.hpp` | C++ candidate | `e5dd693877cbbe2f6e9f9a1388b0e191f1e85569` |
| `ue/invocation/InvocationEndpoint.hpp` | C++ candidate | `f0e49f9b0842dcc9b68fdc240ddfaaf2cda5bd11` |
| `ue/invocation/InvocationOutputs.hpp` | C++ candidate | `69022965ebf414912436c18138637a7dbb3a8bc8` |
| `ue/invocation/ProtectedInvocation.hpp` | C++ candidate | `500c0323e97965eeb204be3fcdd88b06378a901e` |
| `ue/isolation/Admission.hpp` | C++ candidate | `78fb8500dbf9fbdda178f80dc06ef979d6540e0a` |
| `ue/isolation/detail/LinuxImage.hpp` | Internal | `b1d3748b54af79b03fbaa77071d8398054b98ea2` |
| `ue/isolation/detail/LinuxPreparation.hpp` | Internal | `f26f376c118d51b316670b0cb1ae77e5000ef2fc` |
| `ue/isolation/detail/WindowsAdmission.hpp` | Internal | `28643d11af09bddf318a4143f73943c707f05bd2` |
| `ue/isolation/detail/WindowsJob.hpp` | Internal | `adbc605e628ee8475abee5886486a313a8fe6f09` |
| `ue/isolation/detail/WindowsToken.hpp` | Internal | `2dc3e17651caced8054f1ae078f130cde6c5719d` |
| `ue/isolation/LinuxNative.hpp` | C++ candidate | `253643ca78ef3c0acaa2d4d6419486c0b70a175b` |
| `ue/isolation/WindowsLpac.hpp` | C++ candidate | `21609fe5c80b31e81c824ff8cb31eedb711f95fa` |
| `ue/process/ExternalProcess.hpp` | C++ candidate | `337e55a0428ef03f716b6cb5d18c7db17854d944` |
| `ue/process/ExternalProtocol.hpp` | C++ candidate | `70133b833875728aea24aecb4868c2745ff89705` |
| `ue/process/ExternalSession.hpp` | C++ candidate | `9e49d3fc8ee8781de307dd9ac852736d8fd6051d` |
| `ue/resource/LinuxRead.hpp` | C++ candidate | `db3caf2e7c1df8d0bdd2b138621702e3ade92e9d` |
| `ue/resource/ReadProtocol.hpp` | C++ candidate | `799656297497a8aff690b044f61da02d1bd1601e` |
| `ue/resource/ReadSession.hpp` | C++ candidate | `2b068598624dc1cb67f9ab5ca7c0363c8af0663e` |
| `ue/resource/WindowsRead.hpp` | C++ candidate | `56817f43ea5e2b05f825a4926b75ab90b8be2d09` |
| `ue/Version.hpp` | C++ candidate | `56f28a62c912f7e051fae059c0926fe4380d81ce` |

### Implementation dependencies

The exact installed GCC library-only SDK was inspected for direct
project header include directives. This is a lexical include inventory
across conditional branches, not a configured compiler dependency graph.
The 43 C++ headers containing a detail namespace declaration include
public-looking headers; a header-level label alone cannot classify
all declarations.

| Internal header | Direct installed-header includers |
| --- | --- |
| ue/contract/detail/ScalarProfile.hpp | ue/extension/NativePublication.hpp; ue/instance/LocalSession.hpp; ue/process/ExternalSession.hpp |
| ue/extension/detail/NativeLoaderLinux.hpp | ue/extension/NativeLoader.hpp |
| ue/extension/detail/NativeLoaderWindows.hpp | ue/extension/NativeLoader.hpp |
| ue/instance/detail/RemoteTls.hpp | ue/instance/RemoteEndpoint.hpp |
| ue/instance/detail/SessionMessage.hpp | ue/instance/LocalSession.hpp; ue/instance/RemoteSession.hpp |
| ue/isolation/detail/LinuxImage.hpp | ue/isolation/detail/LinuxPreparation.hpp |
| ue/isolation/detail/LinuxPreparation.hpp | ue/isolation/LinuxNative.hpp |
| ue/isolation/detail/WindowsAdmission.hpp | None in installed headers; used by qualification examples |
| ue/isolation/detail/WindowsJob.hpp | ue/isolation/WindowsLpac.hpp |
| ue/isolation/detail/WindowsToken.hpp | ue/isolation/WindowsLpac.hpp |

Do not remove detail headers merely because they are internal.
The canonical [coding standards](../../docs/coding-standards.md#6-files-and-directories)
and existing explicit detail namespace rule already distinguish
implementation from stable public API. The remaining review must
identify public types, functions, templates, members and semantic
contracts, including declarations outside detail whose intended
support status is unclear. Do not silently classify every undocumented
declaration as internal.

## Installed CMake consumer surface

Based on [core targets](../../cmake/CoreTargets.cmake),
[install rules](../../cmake/Install.cmake) and the
[package configuration](../../cmake/UniversalEngineConfig.cmake.in):

- UniversalEngine CONFIG package and ue::core imported static
  library: documented C++23 consumer interface.
- ue::remote: optional imported interface created when the remote
  component is requested on Windows/Linux, with existing OpenSSL
  3.0 minimum SSL/Crypto requirement and Windows ws2_32 linkage.
- The underlying build targets, application/test/benchmark targets,
  fixture targets and private build flags are not automatically
  public installed consumer targets.
- Retain the current ExactVersion CMake package selection and
  compatible native environment requirement. Source compatibility
  policy does not imply binary interoperability. Any change to
  package selection or ABI policy requires explicit justification.

## Material decisions — approved on 2026-12-24

### API-0865-01 — Public C header naming (F007)

The published ABI headers are Activation.h, Contribution.h, Extension.h
and Lifetime.h under ue/abi/. The existing C header convention is
snake_case; these are dual C11/C++23 public ABI declarations.

Recommended A: preserve these four published include paths and explicitly
document the PascalCase convention for public dual-language ABI headers
in ue/abi/. Keep the existing snake_case C-only file convention and
all current C identifier conventions. This resolves the documented
naming discrepancy without introducing a source break, header alias
or change to the ABI.

Alternative B: authorize a single pre-1.0 rename to activation.h,
contribution.h, extension.h and lifetime.h, update all source,
consumer, documentation, package and fixture references, and qualify
all supported configurations. The former path spelling is a source
compatibility break on case-sensitive filesystems. Do not install
case-only forwarding aliases that collide on Windows. The operation
would require the full actual package and independent consumer gates.
Neither alternative changes binary layouts or exported C names by itself.

### API-0865-02 — Stability boundary (F008)

Recommended: stable public source contracts are explicitly inventoried
documented supported interfaces. Internal detail declarations and
required installed implementation headers remain non-contractual,
unless a particular declaration is explicitly documented otherwise.
Optional features are not experimental merely because they are
optional or platform-specific. Introduce experimental classification
only when justified and expressly documented, not as a blanket
exemption from compatibility for an entire subsystem. Review all
ambiguous exposed declarations before the freeze; do not make a
silent compatibility change.

Alternative: treat every installed declaration as a public compatibility
promise. Not recommended: this would freeze incidental helper APIs,
native implementation details and unnecessary constraints.

### API-0865-03 — Source compatibility and freeze

Recommended: implement the already approved versioning policy at the
declared public source-contract boundary; preserve existing identity,
error, ownership, borrowing, lifetime, threading, precondition and
authorization semantics. After 1.0, incompatible changes to declared
public contracts require major version changes; compatible new
functionality minor changes; compatible fixes patch changes. The
existing exact-version native SDK selection is unchanged.
ABI/protocol/schema negotiation and deprecation/migration details
remain subject to Task 087 and subsequent SDK reference work.
Do not freeze before completing the per-interface semantic review,
resolving any demonstrated gaps with necessary approvals, and
qualifying independent installed positive and refusal cases.

Alternative: make a stronger cross-toolchain binary compatibility
promise or an automatic minor-version package matching guarantee.
Not supported by the current qualified evidence; not recommended.

## Approved candidate disposition

The maintainer explicitly approved API-0865-01–03 on 2026-12-24:
retain the published C header paths (alternative A), explicitly
classify the supported public source surface, and apply the existing
public versioning rules without a new binary compatibility promise.
The alternatives above remain the historical decision context.

[SDK Integration](../../docs/sdk-integration.md#v1-public-source-contract)
now contains the 84-header supported C++ interface-family inventory
and shared ownership, borrowing, error, authorization, concurrency
and compatibility boundary. Four C ABI paths are retained for 087;
ten physical detail headers remain installed. No experimental class
is silently assigned. Explicit public aliases of implementation types
are preserved (nine typed IDs and the two remote TLS aliases).
The existing [composition contract](../../docs/composition-contracts.md)
distinguishes externally borrowed interface facets from definition-owned
node/connection spans: preserve both the value-returning Interface
and deleted rvalue span access, not the obsolete branch's interface.
The naming exception is explicit in the
[coding standards](../../docs/coding-standards.md).

The exact main GCC library-only SDK artifact 17795729677, already
audited in the 086.4 closure, was extracted independently for this
review. Its 98 header path/Git blob pairs match the pinned complete
Git inventory (supplemental ordered FNV-1a fingerprint faff6694,
not a cryptographic proof). The 84 public-facing header declarations
were reviewed for interface families; the table is an interface
inventory, not an exhaustive compiler AST or an independent reproof
of each member's behavior. Existing canonical mechanism documents
and exact source declarations remain the semantic specification.
Use source, not a lexical symbol count, to resolve ambiguities.
Existing positive/negative controls and installed header matrix
remain mandatory. No source, test, ABI, include path, package rule,
dependency or CMake target modification is required by these decisions.

Actual new independent installed-SDK evidence: using the original
0.6.0 GCC library-only SDK at exact base and its delivered CMake
consumer, configured GNU 14.2 C/C++ with CMake and Ninja, Release,
explicit exact package location/version and UE_BUILD_ABI_EXAMPLE=ON.
The installed configuration refuses an incompatible exact package
version before selecting the intended version. Built the existing
composition consumer, C11 shared producer, C++ ABI consumer and
negotiation consumer (eight actual build steps); all three executable
consumer controls passed: Composition contracts, Native ABI 1.0
qualification and ABI compatibility and negotiation. This is
supplemental exact-base evidence, not a new Windows run or a general
cross-toolchain binary guarantee.

F007 documentation correction and F008 explicit stability boundary
are candidate dispositions, not a claim that the final V1 is already
released. Complete applicable PR/main qualification and independent
package audits before recording 086.5/086/G06 closure. The canonical
technical documentation changes are outside the conservative
lightweight documentation allowlist; expect full qualification.
Next task after closure is 087, with ABI/wire inventory preceding
any new material negotiation/evolution decisions.

## Qualified closure

[PR 89 exact-main closure](https://github.com/GProcess/universal-engine/pull/89#issuecomment-8045929060)
records the final documentation namespace correction, all original
qualified candidate evidence and five matching exact-tree main impact
receipts. Task 086.5, parent Task 086 and G06 are closed. Continue
[087.1](087-1-binary-wire-inventory.md); no release or further ABI
compatibility commitment follows from the C++ source inventory.
