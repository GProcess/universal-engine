# Task 089.2 — Process, isolation and resource reference

Status: candidate increment; qualification pending.

Follows [interaction and instance reference](089-2-interaction-instance-reference.md).

| Reviewed public header | Exact Git blob | Extracted declarations |
| --- | --- | ---: |
| ue/isolation/WindowsLpac.hpp | 21609fe5c80b31e81c824ff8cb31eedb711f95fa | 23 |
| ue/process/ExternalProcess.hpp | 337e55a0428ef03f716b6cb5d18c7db17854d944 | 42 |
| ue/process/ExternalProtocol.hpp | 70133b833875728aea24aecb4868c2745ff89705 | 26 |
| ue/process/ExternalSession.hpp | 9e49d3fc8ee8781de307dd9ac852736d8fd6051d | 31 |
| ue/resource/ReadProtocol.hpp | 799656297497a8aff690b044f61da02d1bd1601e | 16 |
| ue/resource/ReadSession.hpp | 2b068598624dc1cb67f9ab5ca7c0363c8af0663e | 25 |
| ue/resource/LinuxRead.hpp | db3caf2e7c1df8d0bdd2b138621702e3ade92e9d | 17 |
| ue/resource/WindowsRead.hpp | 56817f43ea5e2b05f825a4926b75ab90b8be2d09 | 17 |

Added explicit signature/member lists and mechanism-specific contract
notes to existing installed guides, excluding private/detail declarations.
Extraction follows the current header layout, not a general C++ parser.
No executable examples, native code, package membership or CI policy
changed. Cumulative reference inventory reaches 84/84 header families.
The consolidated candidate requires coverage, semantic and link checks;
no new native execution or rendering. No release authorization.
