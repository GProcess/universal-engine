# Round 64 — Local Multi-Instance Interaction

Task 068. LOC-64-01–LOC-64-12 approved on 2026-12-23 conditional on
[PR 62 closure](https://github.com/GProcess/universal-engine/pull/62#issuecomment-7995986010);
condition satisfied.

| ID | Approved decision |
| --- | --- |
| LOC-64-01 | Optional module, independent of the minimal mandatory core. |
| LOC-64-02 | Separate stable logical identity and unique incarnation identity. |
| LOC-64-03 | Explicit decentralized local publication/discovery. |
| LOC-64-04 | Unix stream sockets and Windows named pipes. |
| LOC-64-05 | Mutual cryptographic authentication and native identity checks where available. |
| LOC-64-06 | Explicit trust association; deny by default, no automatic enrollment. |
| LOC-64-07 | Versioned capability/contract negotiation, reuse M03. |
| LOC-64-08 | Executing instance retains authority, no implicit authority transfer. |
| LOC-64-09 | Real cooperation of independently started instances. |
| LOC-64-10 | Bounded messages, quotas and monotonic deadlines. |
| LOC-64-11 | Disconnect, stale incarnation, restart and uncertain outcome semantics. |
| LOC-64-12 | Native positive/negative, authentication, concurrency, performance and allocation qualification. |

Initial profile: exact public descriptors exchanged through a caller-selected
trusted discovery mechanism; no mandatory registry, service, automatic scanning
or enrollment. A descriptor contains a logical 256-bit identifier, freshly
generated incarnation identifier and native process ID. Endpoint names derive
from the incarnation. A pairwise 256-bit secret is supplied by the trusted
host (not a password or public descriptor); use native OS HMAC-SHA-256 and
random generation. Bind both descriptors, fresh challenges, roles, protocol
and negotiated contract in the authentication transcript. The initial local
same-user trust model does not protect an already compromised same-user
process or shared secret. Refuse unavailable crypto, mismatched native
identity or stale incarnation. No remote transport, key distribution or
persistent trust store in this task. Discovery is explicit descriptor
publication, not automatic system-wide enumeration.

Qualification of the implementation, including independent process fixtures,
local authority and uncertain outcomes, must precede integration.
