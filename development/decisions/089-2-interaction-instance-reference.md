# Task 089.2 — Interaction, instances and isolation foundations

Status: candidate increment; qualification pending.

Follows [native extension reference](089-2-native-extension-reference.md).

| Reviewed public header | Exact Git blob | Extracted declarations |
| --- | --- | ---: |
| ue/extension/ExtensionInteraction.hpp | 91229cc2ab76393223c8f934275f8e8ce77c3a90 | 51 |
| ue/extension/ExtensionLoading.hpp | c5a9741865f56e329adeb1fb7492c3c391874364 | 29 |
| ue/instance/LocalInstance.hpp | bae1b32b6877250ef803ed2274b786207a6c6551 | 20 |
| ue/instance/LocalSession.hpp | 24b19da587e54deccc02c80d96579209f2be8a9f | 24 |
| ue/instance/RemoteEndpoint.hpp | 43656148fd3d865fd549224fc792ee14835846d6 | 23 |
| ue/instance/RemoteSession.hpp | 0e3ce45de0197ebc7a5e1df658c8f357d96f5407 | 25 |
| ue/isolation/Admission.hpp | 78fb8500dbf9fbdda178f80dc06ef979d6540e0a | 53 |
| ue/isolation/LinuxNative.hpp | 253643ca78ef3c0acaa2d4d6419486c0b70a175b | 23 |

Added explicit signature/member lists and mechanism-specific contract
notes to existing installed guides, excluding private/detail declarations.
Extraction follows the current header layout, not a general C++ parser.
No executable examples, native code, package membership or CI policy
changed. Cumulative reference inventory reaches 76/84 header families.
No new native execution or rendering. Remaining Windows isolation,
process and resource families follow in this same candidate.
No release authorization.

The final candidate also explicitly restores the local and remote namespace
aliases and their profile constants, identities, policies, failure/outcome
records and free identity factory. The initial layout-based extraction
had skipped those declarations when it encountered namespace aliases.
