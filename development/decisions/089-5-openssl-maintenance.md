# Task 089.5 — OpenSSL qualification maintenance (RC-0895-02)

Status: approved correction; implementation and full qualification pending.

Maintainer [approval](https://github.com/GProcess/universal-engine/pull/119#issuecomment-8071343075),
2026-12-25. Base `733d3c7413256d4fedce45cad234e5e9f038d3bd`, tree `2983c7a4f308b642b525b553cbe36ebb88390ed7`.
Preserve the [RC identity and pre-integration evidence](089-5-rc-identity.md)
and [PR 119 receipts](https://github.com/GProcess/universal-engine/pull/119#issuecomment-8071006252).
The integrated RC at the base passed its five full workflows; its original
archives and evidence remain historical, not release assets for a changed
candidate. No tag or release authorized.

## Qualification inputs

OpenSSL 3.6 public support ended 2026-11-01.
[Upstream lifecycle](https://openssl-library.org/post/2026-11-01-eol34-36/)
and [downloads](https://openssl-library.org/source/) identify 3.5.10
(2026-12-01) as the current 3.5 LTS release; support through 2030-04-08.
Do not require a new mandatory product dependency or change the public
OpenSSL 3.0 minimum compatibility contract solely for the hosted gate.
Linux still uses distribution-maintained packages. Exact Noble
qualification logs for base producer jobs 160185330448 and 160185330506
show libssl-dev, libssl3t64 and openssl updated from 3.0.13-0ubuntu3.16
to 3.0.13-0ubuntu3.18, meeting
[USN-9466-1](https://ubuntu.com/security/notices/USN-9466-1).
Retain signed archive and minimum revision checks; refresh before release.

Use the full x64 development kit from Shining Light Productions on
disposable hosted Windows runners, not the Light edition or the
preinstalled 3.6.5. Supplier choice: retain the conventional Windows
binary distribution layout, including Debug and Release MSVC libraries;
avoid an independent OpenSSL source build in every CI job. The
[publisher checksum inventory](https://github.com/slproweb/opensslhashes)
blob `d547806f90a6cac3617b23effe9dc7bccda43e2c` records:

- URL: https://slproweb.com/download/Win64OpenSSL-3_5_10.msi
- Size: 297844736 bytes.
- SHA-256: `de2ed29c29fc2ad9ebfc2dc8cc76f1e4a4c413a265e49bec2532b49f21719042`.

Check size, pinned hash and valid expected publisher Authenticode
signature before administrative extraction into a fresh job-local
directory. No machine-wide install or uninstallation, shared cache,
floating latest, or fallback to 3.6.5. Reject ambiguous layout and
missing or unexpected inputs. The probe actually builds Debug and
Release, verifies the exact header/runtime version and resolves both
loaded DLLs to the extracted bin directory. The native and independent
SDK qualification gates check actual OpenSSL CMake cache input paths
and rerun the two runtime probes from the configured build directory
in the actual qualification environment. These checks do not prove the provenance of every DLL loaded by every
arbitrary downstream application. Local consumer behavior and installed
package membership remain unchanged. The provider transfer and extra
probe have a CI cost; do not claim a new product footprint.

## Advisory disposition at 2026-12-25

[December 22 upstream advisory](https://openssl-library.org/news/secadv/20261222.txt)
identifies three Low severity issues; fixes are scheduled for 2027-01-26.
3.5.11 is not yet a released LTS version. The current reviewed engine
profile uses TLS_method with TLS 1.3 minimum and maximum, bounded
certificate list and verification depth, explicit trust anchor, peer
certificate validation, no verification-error override (nullptr callback)
and exact pin checks in include/ue/instance/detail/RemoteTls.hpp.

| Advisory | Scope disposition |
| --- | --- |
| CVE-2026-95690 | DTLS handshake reassembly; current TLS-over-stream profile does not use DTLS. |
| CVE-2026-121481 | Upstream states 3.5 and 3.0 are unaffected; no general downstream 4.x claim. |
| CVE-2026-120664 | Noncanonical RFC 3779 chain with verification-error acceptance; current profile preserves default failure, depth 4 and 32768-byte certificate list. Review any future custom verification or new profile separately. |

These are scoped applicability dispositions for the engine profile,
not a blanket absence-of-vulnerabilities claim or a substitute for
updating OpenSSL. Review current upstream and Ubuntu advisories again
at publication and update the pin when a maintained patch is released.
Do not redistribute the third-party MSI, DLLs or development kit in
Universal Engine archives. Reassess dependency and license inventory.

## First hosted qualification and corrective diagnostic

Initial PR 120 candidate `051370c15b910ee03043e9e4069cca97e2a4aebb`: all five workflows completed
with failure. Linux full native and sanitizer jobs, both Linux distribution
aggregates, critical coverage and bounded fuzzing passed. Windows refused
the downloaded MSI after size and SHA-256 verification, at the publisher
signature gate; no extraction or DLL execution occurred. The original
message did not identify which signature condition failed. Retain the
exact pinned digest and the valid expected-publisher requirement, and
log the actual public Authenticode status, certificate subject, issuer
and thumbprint before refusal. Do not infer the cause or accept a
different publisher without independent evidence. The formatter reported
one wrapping violation in the new probe. Clang static analysis correctly
refused an unlisted Windows-specific source. Reconcile the exact named
Windows-only inventory across shard producer and aggregate, add refusal
controls for other counts, and include the actual probe in MSVC native
static analysis. Existing engine diagnostic dispositions and other
analysis gates remain unchanged.

## RC-0895-03 — Authenticated official source

The second candidate `98815e110699d7c65d1500b16400cff87c224b4c` confirmed NotSigned on
all inspected MSI downloads after the correct hash, with no extraction
or execution. Formatting and Linux analyzer corrections passed. The
maintainer [approved RC-0895-03](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8072130916)
on 2026-12-25. The MSI acquisition path above is superseded, not a
permitted fallback. Use the official 3.5.10 source release:

- https://github.com/openssl/openssl/releases/tag/openssl-3.5.10
- Tarball: 53337293 bytes, SHA-256 `809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03`.
- Detached signature: 931 bytes, SHA-256 `4e5d2a47208b18db1859b1c612bdb09b57a53c2941b643ace215081a0582798d`.
- [Canonical primary signing fingerprint](https://www.openssl-library.org/source/):
  `B146647E45A7B33947AB226B2A2C87D161692D40`. Import official
  pubkeys.asc into a fresh isolated keyring; require successful GnuPG
  verification, one valid signature linked to the pinned primary key,
  and no expiry/revocation/error status before source extraction.

One bounded Windows x64 producer per full workflow builds official
VC-WIN64A, shared Release with native Perl, NASM, MSVC and nmake. Use
no-tests to build the qualification dependency, not the upstream test
suite; no claim that upstream's exhaustive tests were executed. Actual
engine Debug and Release link to the same built shared runtime and
import libraries (OpenSSL-owned objects use the OpenSSL release API
for allocation and destruction). Verify runtime location and exact
header/version in each consumer. Retain upstream config, license and
applicable dynamic modules; set explicit relocated configuration/module
paths for CI. No product dependency or installed distribution membership
changes.

Producer and consumer receipts identify exact GitHub revision, run,
attempt, authenticated source, signer and compiler. Transfer only
bounded regular-file kit inventory, with per-file hashes and the
provider's original ZIP digest checked before safe extraction. No
shared cache, cross-run or previous-attempt fallback. Existing native
and independent SDK checks remain mandatory; failed producer prevents
Windows qualification and required gates passing. Existing Linux work
retains its own package gate. The additional producer is recorded in
each full workflow inventory, giving 58 jobs rather than 53. Required
named protection gates are unchanged. Dependency and workflow changes
require full PR and full main qualification, not exact-tree reuse.

No new OpenSSL binaries enter the engine's nine publishable archives.
The CI-only kit includes the upstream license. Record actual producer
and consumer evidence, original kit bytes and final engine distribution
audits before SBOM/release preparation.

## Required evidence

Run all five full PR and main workflows because qualification inputs
and scripts change. Inspect actual official Windows source acquisition, signature,
MSVC build, same-run original kit, Debug and Release probes, cache receipts
and real native/installed remote TLS and independent-process controls.
Verify Linux package revisions, no-app/library-only, native confinement,
sanitizers and analysis, benchmark/coverage gates. Require all applicable
job steps, exact revisions and original-byte distribution audit of all
11 profiles in both phases. No source or ABI/protocol version change.
Reconcile all mandatory RC scenarios against new results, prepare new
exact-revision SBOM, notes and release manifest only after qualification,
then obtain separate publication approval. No tag or publication here.
