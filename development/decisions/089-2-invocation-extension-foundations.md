# Task 089.2 — Invocation and extension foundations

Status: candidate increment; qualification pending.

Follows [PR 113 qualified integration](https://github.com/GProcess/universal-engine/pull/113#issuecomment-8067873293).

| Reviewed public header | Exact Git blob | Extracted declarations |
| --- | --- | ---: |
| ue/invocation/InvocationEndpoint.hpp | f0e49f9b0842dcc9b68fdc240ddfaaf2cda5bd11 | 14 |
| ue/invocation/InvocationOutputs.hpp | 69022965ebf414912436c18138637a7dbb3a8bc8 | 22 |
| ue/invocation/Invocation.hpp | e5dd693877cbbe2f6e9f9a1388b0e191f1e85569 | 10 |
| ue/invocation/ProtectedInvocation.hpp | 500c0323e97965eeb204be3fcdd88b06378a901e | 21 |
| ue/extension/Metadata.hpp | 6fbdc0d690547cd8309ba509e218447b4e8b1a5f | 46 |
| ue/extension/Trust.hpp | 2635fba8488e591fc2bfd6a6459f1fee12b6c417 | 17 |
| ue/extension/Dependencies.hpp | 49ace9c7b9866d93b1ce7227dcb84d6e4e7e03e6 | 26 |
| ue/extension/Activation.hpp | 9f69743c645827041cd3727a5a4c2ce002251c1e | 20 |

Added explicit signature/member lists and mechanism-specific contract
notes to existing installed guides, excluding private/detail declarations.
Extraction follows the current header layout, not a general C++ parser.
No executable examples, native code, package membership or CI policy
changed. Cumulative reference inventory reaches 60/84 header families.
No new native execution or rendering. Remaining extension, instance,
isolation, process and resource families follow in this same candidate.
No release authorization.
