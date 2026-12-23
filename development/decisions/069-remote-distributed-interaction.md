# Round 65 — Remote Distributed Interaction

Task 069. REM-65-01–REM-65-12 approved on 2026-12-23 conditional on
[Task 068 closure](https://github.com/GProcess/universal-engine/pull/63#issuecomment-7998849280);
condition satisfied.

| ID | Approved decision |
| --- | --- |
| REM-65-01 | Optional network module, independent of the minimal mandatory core. |
| REM-65-02 | TCP, IPv4 and IPv6, explicitly configured endpoints. |
| REM-65-03 | TLS 1.3 exclusively for the initial remote profile. |
| REM-65-04 | OpenSSL as an optional cross-platform dependency. |
| REM-65-05 | Mutual certificate authentication and explicit instance identity association. |
| REM-65-06 | Strict peer verification, deny by default, no automatic enrollment. |
| REM-65-07 | Explicit peer configuration, no mandatory central registry or automatic exposure. |
| REM-65-08 | Reuse existing M03 contracts and portable boundary framing. |
| REM-65-09 | Authority remains exclusively with the executing instance. |
| REM-65-10 | Bounded connections, messages, consumption and deadlines. |
| REM-65-11 | Disconnect, interruption, replay and indeterminate outcomes; no implicit retry. |
| REM-65-12 | Windows/Linux network, adversarial, cryptographic, performance and allocation qualification. |

Initial implementation uses explicit trust anchors and exact SHA-256 peer
certificate fingerprints, TLS 1.3 mutual authentication, a distinct profile
ALPN, and no early data, resumption or automatic certificate enrollment.
Transport must bind the authenticated peer to the configured instance identity.
The caller owns key provisioning; no cloud, automatic discovery, DHT, relay,
NAT traversal or distributed consensus is required by this profile.

Implementation in progress. The internal TLS primitive and in-memory
cryptographic controls are the first increment. TCP endpoints, bounded
transport, M03 protected invocation, installed SDK example and full
qualification remain necessary before integration. No final qualification
claim or publication is authorized by this decision record.
