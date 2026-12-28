# Task 097 — Platform Usability, Distribution and Hardening

The maintainer [approved all six A choices](https://github.com/GProcess/universal-engine/pull/131#issuecomment-8133547774)
on 2026-12-28. See the [proposal and alternatives](https://github.com/GProcess/universal-engine/pull/131#issuecomment-8133270169)
and the [M09 plan](m09-task-plan.md). Tasks 095 and
[096](https://github.com/GProcess/universal-engine/pull/131#issuecomment-8133267873)
are closed. Baseline `2563b59916b1c108edba21a1ef9c71f8e414c0a1`,
tree `a0c4eed9cb4ebfa12bf17a6dcf7119ab42e58c6c`.

| Decision | Approved scope |
| --- | --- |
| PD-097-01 · Distribution | Ship the passive, empty-inventory host in qualified Runtime and Complete, with its own guide, examples, dependency notices and loader requirements. Put the separately selected capacity host and both dormant producers in Complete only. Keep the three profiles, standalone legacy path, independent SDK and explicit source-build opt-in. |
| PD-097-02 · Deployment identity | Build producers first. Independently validate the exact staged pair and provenance before binding their immutable identities to the prebuilt capacity host. Require separate protected administrator approval of those bytes, environment and import closure at the target. Installation alone grants nothing. Any change to approved bytes or trust conditions requires renewed approval. Keep package identity checks separate from authorization. Keep the existing Linux fixed location and live checks. |
| PD-097-03 · Windows | Target the same installed mixed journey on Windows x64 and glibc Linux x64. Establish and qualify a Windows-specific policy for a fixed administrator-controlled local location, ownership and ACLs, reparse and replacement refusal, file identity, imports, launcher, child lifetime and restricted receipt target. Refuse on missing evidence. Review concrete OS trust rules before implementing any unresolved security choice. |
| PD-097-04 · Receipt | Include optional receipt support in the deployment executable only, still disabled until separate administrator opt-in, an independently provisioned private target and every live grant and target check pass. Preserve no overwrite, no automatic retry and uncertainty reporting. |
| PD-097-05 · User experience | Keep explicit file selection and current schemas. Ship working offline check, discovery, invocation and saved-plan examples, refusal guidance keyed to existing outcomes, clean side-by-side installation, explicit migration and rollback with fresh approval. Test redaction of sentinel paths, inputs and operator data. |
| PD-097-06 · Resource evidence | Use paired 15+ sample scenarios under OP-091-06 on each toolchain. Compare legacy vs host startup, direct V1 vs equivalent operation and installed end-to-end runs, cold/warm states, discovery, invocation, composition and cleanup. Separate child costs, CPU, peak memory, allocation controls, idle and installed/archive sizes. Explain regressions and investigate unresolved anomalies before acceptance. |

The maintainer also [approved PD-097-07 and PD-097-08, both A](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8133906848).
The [trust review](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8133665917)
defines the operational boundaries.

| Decision | Approved scope |
| --- | --- |
| PD-097-07 · Operator | One approved non-elevated SID at a time under the protected x64 Program Files known folder. Reject impersonation, elevation, unsupported filesystems, reparse traversal, replacement and operator-writable deployment files. |
| PD-097-08 · Receipts | One protected schema 2 approval for prebuilt hosts. Bind source revision, host, both producers, operator and approval reference. Require an explicit receipt switch, initially off. Recheck authorization before each effect. Preserve schema 1 source deployments. |

## Installation and authority

```mermaid
flowchart TD
    A["Verified archive"] --> B["Runtime or Complete"]
    A --> C["SDK only"]
    B --> D["CLI and passive host"]
    B --> E["Complete only · dormant capacity deployment"]
    E --> F{"Independent target approval and live checks"}
    F -->|Absent| G["Refuse"]
    F -->|Valid| H["Admitted computation"]
    H --> I{"Separate receipt approval and live authority"}
    I -->|Valid| J["Exclusive receipt creation"]
    I -->|Absent| K["No write"]
```

The [qualified passive increment](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8134135883) installs
the passive executable, examples and license when both application and
host are enabled. It tests actual extracted archives, including selection
refusal, and extends the independent audit inventory. The SDK and legacy
executable have no new mandatory dependency. The source host option stays
off by default. See the [walkthrough](../../docs/user-guide.md#optional-operational-host).

The passive host cannot grant itself access to a deployment. The existing
Linux capacity target still requires separately approved inputs. Shipping
the Complete-only deployment adds a staged producer check before binding
and a separate [administrator procedure](../../docs/user-guide.md#prebuilt-capacity-deployment).
Qualify positive and negative installed journeys on both operating systems. Keep test-only identities out of
production packages. Verify sealed and altered files, unsupported trust,
receipt denial and independently observed effects, upgrade, removal,
confidentiality and paired resource evidence before closure.

Retain compatible V1 consumers and exact SDK selection, full applicable
qualification and independent byte audits. Task 098 and publication are
separate. No version transition is included.
