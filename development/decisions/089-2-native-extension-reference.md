# Task 089.2 — Native extension lifecycle and selected services

Status: candidate increment; qualification pending.

Follows [invocation and extension foundations](089-2-invocation-extension-foundations.md).

| Reviewed public header | Exact Git blob | Extracted declarations |
| --- | --- | ---: |
| ue/extension/NativeLoadTypes.hpp | bbe3b920bc3bf3f8bfbd0ba012e27d8f95f4c81b | 17 |
| ue/extension/NativeLoader.hpp | dcbdae7268a7710a22973372b7dedc3baa57c24c | 25 |
| ue/extension/NativePublication.hpp | ada6877e29226f0f0bf7b6586cb5e797d42f4f0f | 31 |
| ue/extension/NativeLifetime.hpp | f976b0399425b41af3e0cc6d695f66800e397365 | 21 |
| ue/extension/NativeReplacement.hpp | c8b9d6db7c758f805dd4631643fa1a3fb375c243 | 30 |
| ue/extension/ExtensionPoints.hpp | deb5085079e9f0180356579413341b93b5fd0584 | 35 |
| ue/extension/ExtensionAuthority.hpp | 27e2bca3dbed1454b69a02bf21b893989ab36493 | 45 |
| ue/extension/ExtensionExecution.hpp | 059c8e2c53470ddb5550ef9d47c8142222e327ff | 40 |

Added explicit signature/member lists and mechanism-specific contract
notes to existing installed guides, excluding private/detail declarations.
Extraction follows the current header layout, not a general C++ parser.
No executable examples, native code, package membership or CI policy
changed. Cumulative reference inventory reaches 68/84 header families.
No new native execution or rendering. Remaining extension, instance,
isolation, process and resource families follow in this same candidate.
No release authorization.
