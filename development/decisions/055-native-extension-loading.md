# Round 51 — Native Extension Loading

Approved by the maintainer on 2026-12-21. Task 055, M05.

| ID | Approved decision |
| --- | --- |
| LOAD-51-01 | Optional portable contract and separate Windows/Linux native adapters; no mandatory loader in core. |
| LOAD-51-02 | Explicit host selection, exact current trust and dependency-plan binding, prerequisites-first order. |
| LOAD-51-03 | Established SHA-256 of the prepared content, no path-only trust or proprietary cryptography. |
| LOAD-51-04 | Effective protected content binding until load; refuse absent protection. |
| LOAD-51-05 | Windows native APIs, absolute protected location, restricted DLL search without global changes. |
| LOAD-51-06 | Linux immediate/local dlopen, sealed snapshot, no mutable-path fallback. |
| LOAD-51-07 | Explicit trusted native environment/import policy distinct from logical dependencies. |
| LOAD-51-08 | Canonical owned symbol, negotiate only known declared ABI. |
| LOAD-51-09 | Move-only module ownership; no escaping raw function pointer; bounded retention without unsafe unloading. |
| LOAD-51-10 | Structured phase/native diagnostics, conservative effects distinction, no rollback claim. |
| LOAD-51-11 | Trusted native in-process only; no implicit authority, sandbox, activation or publication. |
| LOAD-51-12 | Independent DLL/SO fixtures, pre-load refusal, substitution, dependencies, symbol/ABI failure, lifetime, native errors, installed SDK and separate preparation/loading measurements; full qualification. |

Initial adapter uses CNG on Windows and optional OpenSSL Crypto on Linux.
Host environment protection is an explicit trusted precondition, not
inferred from file locking, sealed bytes or loader flags alone.
See [implementation contract](../../docs/native-extension-loading.md).
