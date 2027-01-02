# Development continuity

Workflow: [active Git revision](WORKFLOW.md). Public versions follow [unified versioning](VERSIONING.md). This is a minimal entry point, not a second roadmap or a duplicate Git log.

## Resume

Read AGENTS.md and WORKFLOW.md at the verified main revision, check the [roadmap](../docs/roadmap.md), actual open PRs, refs, and applicable workflow results. Use the latest verified state, not the last written status if they differ. If a candidate is open, resume its unresolved qualification or implementation gate; do not recreate it. If the migration PR is still open, finish its qualification before starting product work.

## Migration baseline

Product main at migration start: 6eb5a7f0351aef6bc45a0fb712cf1af5e7bd2037. [PR 28](https://github.com/GProcess/universal-engine/pull/28) integrated Task 044. Local synchronization was reported successful by the maintainer and reconciled with public main. Development and official product version were 0.2.0; M03 complete, M04 4/10, 44/90 tasks closed. These are historical snapshot values, not dynamic counters. The [roadmap](../docs/roadmap.md), releases and Git history supersede this snapshot.

## Strategic direction

[SEC-STRATEGY, option C](../docs/universal-vision.md#6-security-and-governance-across-all-horizons)
was approved on 2026-12-31. Apply Maximum Modular and Configurable Security
to the engine and to security capabilities for external applications.
Preserve the mandatory baseline. If a required guarantee is unavailable,
refuse the affected operation. Specific mechanisms remain subject to the
applicable decisions and qualification.

The approved [Universal Ecosystem vision](../docs/universal-vision.md)
consolidates the long-term scope, naming, twelve dimensions and prospective
post-V1 horizons. The pre-V1 conceptual review is recorded in section 8.1
of the vision; it found no demonstrated architectural blocker and is not
a proof of total coverage. The V1 roadmap is complete.
The [post-V1 strategic review](../docs/universal-vision.md#83-approved-v1-strategic-review-2026-12-26)
selected multidirectional orientation D and initial milestone A, M09.
The maintainer approved M09-P01–P07 on 2026-12-26. See the
[complete planning record](decisions/m09-task-plan.md) and
[canonical roadmap](../docs/roadmap.md#181-m09---operational-software-platform).
The [planning gate](https://github.com/GProcess/universal-engine/pull/124#issuecomment-8087568299)
is qualified and integrated at `18bc0bae6204cd16f6dc96dfb8e073002283672e`.
The maintainer approved [OP-091-01–06](decisions/091-operational-platform-preflight.md)
on 2026-12-26; [Task 091 closure](https://github.com/GProcess/universal-engine/pull/125#issuecomment-8087730560)
is integrated at `2195e06accad2fbccb6b7fbe067e1def250f4285`.
The maintainer approved [HA-092-01–06](decisions/092-host-assembly.md)
and the [prospective M10–M15 trajectory](../docs/roadmap.md#182-prospective-ecosystem-trajectory-m10m15)
on 2026-12-26. [Task 092 qualified and closed](https://github.com/GProcess/universal-engine/pull/127#issuecomment-8103458613)
at `053c87dfd6e950260aa202f1490993bc4b7ffd97`.
The maintainer approved [DL-093-01–06](decisions/093-operational-discovery.md)
on 2026-12-26. [Task 093 qualified and closed](https://github.com/GProcess/universal-engine/pull/128#issuecomment-8120026082)
at `4232cdd2639074b9e585ba63491412f2cb0dad0c`.
The maintainer approved [IC-094-01–06](decisions/094-generic-invocation.md)
on 2026-12-27. [Task 094 qualified and closed](https://github.com/GProcess/universal-engine/pull/129#issuecomment-8121601103)
at `ae606c59bb488736082619de2fda422054796df9`.
The maintainer approved [DC-095-01–06](decisions/095-declarative-composition.md).
[Task 095 qualified and closed](https://github.com/GProcess/universal-engine/pull/130#issuecomment-8128023224)
at `5a32fcf98c3b7924000a6a3d6c9cb2e3f9b39cf8`.
The maintainer approved [RI-096-01–06](decisions/096-representative-integrations.md)
conditional on Task 095 closure, now satisfied.
[Task 096 qualified and closed](https://github.com/GProcess/universal-engine/pull/131#issuecomment-8133267873)
at `2563b59916b1c108edba21a1ef9c71f8e414c0a1`.
The maintainer approved [PD-097-01–08](decisions/097-platform-distribution.md)
on 2026-12-28. [Task 097 qualified and closed](https://github.com/GProcess/universal-engine/pull/132#issuecomment-8146841688)
at `7647c48b9be3f60ed3196ec7e98ac567f7465149`.
The maintainer selected the 1.1.0 build identity for
[Task 098](decisions/098-operational-platform-qualification.md) on 2026-12-28.
[Task 098 and M09 qualification](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148292361)
closed at `4089695375d695c07913550420748caef8cc89a4`.
Following [specific approval](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148370886),
[v1.1.0](https://github.com/GProcess/universal-engine/releases/tag/v1.1.0)
was published as the latest stable release on 2026-12-28.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/133#issuecomment-8148469937)
verifies the tag and all 18 files. [Documentation closure](https://github.com/GProcess/universal-engine/pull/134#issuecomment-8148615093)
followed at `fe1465ae9db5d427a72b6924d4b0fa40dc8d68cd`.

The maintainer approved [M10-P01–P06](decisions/m10-task-plan.md),
[Tasks 099–108 and M10-E01–E12](../docs/roadmap.md#183-m10---integration-and-interoperability)
on 2026-12-28. The [planning gate](https://github.com/GProcess/universal-engine/pull/135#issuecomment-8148711455)
closed at `d0ddf7529a9fc7d84a310e2897e60a00629d7c80`.
See [Task 099](decisions/099-interoperability-preflight.md) and its PR
for IP-099-01–06 and the applicable approval status. Task 100 requires
the preflight and applicable design decisions. Keep 1.1.0 until a
separate version decision.
[Task 099 closed](https://github.com/GProcess/universal-engine/pull/136#issuecomment-8148918972)
at `bcb57df1f70ae4e3f8b30426af979e7831f76ebe`. The maintainer approved
[DT-100-01–05](https://github.com/GProcess/universal-engine/pull/136#issuecomment-8149140122).
[Task 100 qualified and closed](https://github.com/GProcess/universal-engine/pull/137#issuecomment-8152089111)
at `fc648fd0c6ff68cb412b7b43e77c1f724d5dc2fe`.
The maintainer approved priority [CI iteration optimization #138](https://github.com/GProcess/universal-engine/issues/138)
before Task 101. The [development lane is qualified and closed](https://github.com/GProcess/universal-engine/pull/139#issuecomment-8154974630)
at `9145e3efd767fcd171c9edea39d2dc363b1d647d`.
The [OpenSSL sharing increment](https://github.com/GProcess/universal-engine/pull/140#issuecomment-8158414787)
and [isolated cache experiment](https://github.com/GProcess/universal-engine/pull/141#issuecomment-8165196377)
are qualified and closed. [Issue #138](https://github.com/GProcess/universal-engine/issues/138)
is closed; production cross-run cache and broader proof reuse remain deferred.
The maintainer approved [AD-101-01–03](https://github.com/GProcess/universal-engine/pull/141#issuecomment-8165584678)
on 2026-12-28. See [Task 101](decisions/101-explicit-adapters.md)
for the approved contract and qualification scope.
[Task 101 qualified and closed](https://github.com/GProcess/universal-engine/pull/142#issuecomment-8167274047)
at `1a36bae3699a50313faf33ad13f6f67824675b42`. The maintainer approved
[IO-102-01 through IO-102-04](https://github.com/GProcess/universal-engine/pull/142#issuecomment-8167600459)
on 2026-12-29. [Task 102](decisions/102-bounded-exchange.md)
[qualified and closed](https://github.com/GProcess/universal-engine/pull/143#issuecomment-8182616405)
at `379b4b9e4836ee60335242284202e8d48a3642fb`. The maintainer approved
[WA-103-01 through WA-103-05](https://github.com/GProcess/universal-engine/pull/143#issuecomment-8182461510)
on 2026-12-29. [Task 103](decisions/103-optional-wasm.md)
[qualified and closed](https://github.com/GProcess/universal-engine/pull/144#issuecomment-8184716824)
at `a7c9daabf81beb29266dcb65d69ce4ec71d3d9a9`. The maintainer approved
[HC-104-01–05](https://github.com/GProcess/universal-engine/pull/144#issuecomment-8184913522).
[Task 104](decisions/104-host-composition.md)
[qualified and closed](https://github.com/GProcess/universal-engine/pull/145#issuecomment-8193077912)
at `e3fd0351897898a8218d9e3c76a2d4b3ada7c4a8`. The maintainer approved
[RA-105-01–04](https://github.com/GProcess/universal-engine/pull/145#issuecomment-8192827282)
on 2026-12-29. [Task 105](decisions/105-representative-applications.md)
[qualified and closed](https://github.com/GProcess/universal-engine/pull/146#issuecomment-8195265767)
at `ce0f35ce47f7cb0ff0b9fb1e4ec00770e8f8d4c9`. The maintainer approved
[SR-106-01 A](https://github.com/GProcess/universal-engine/pull/146#issuecomment-8200971678).
[Task 106](decisions/106-security-resources.md)
[qualified and closed](https://github.com/GProcess/universal-engine/pull/147#issuecomment-8202869493)
at `b0786946ca95c467fda920ecf331292dde1b95d3`. The maintainer approved
[IM-107-01 A](https://github.com/GProcess/universal-engine/pull/147#issuecomment-8203584816)
on 2026-12-30. [Task 107](decisions/107-installation-migration.md)
[qualified and closed](https://github.com/GProcess/universal-engine/pull/148#issuecomment-8216313312)
at `03ef38d1e3fe552c3d23736e3a7b15bc4467d05f`. The maintainer approved
[IQ-108-01 A](https://github.com/GProcess/universal-engine/pull/148#issuecomment-8216313645) on 2026-12-30.
[Task 108](decisions/108-interoperability-qualification.md) and M10
[qualified and closed](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8218005496)
at `6e09d5d0479aa3510bc6e4f27f6b97a919a93118`.
After [branch cleanup](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8218334039)
and [specific approval](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8218486380),
[v1.2.0](https://github.com/GProcess/universal-engine/releases/tag/v1.2.0) was published
as the latest stable release on 2026-12-30. The [publication receipt](https://github.com/GProcess/universal-engine/pull/149#issuecomment-8219008778)
verifies the tag and all 22 files, including both Applications profiles.

On 2026-12-30 the maintainer [approved Plan A](https://github.com/GProcess/universal-engine/pull/150#issuecomment-8219426777),
[M11-P01–P06](decisions/m11-task-plan.md) and
[Tasks 109–118 with M11-E01–E12](../docs/roadmap.md#184-m11---persistent-and-distributed-operation).
The [planning gate](https://github.com/GProcess/universal-engine/pull/151#issuecomment-8219495020)
closed at `c3b16569faca03f80402c8c330bbb98636af4adf`.
[Task 109](decisions/109-operational-preflight.md) maps current boundaries
and test gaps. Check its PR for qualification and subsequent decisions.
The maintainer approved [FH-110-01–03 A](https://github.com/GProcess/universal-engine/pull/152#issuecomment-8219872910).
[Task 110](decisions/110-foreground-host.md) [closed](https://github.com/GProcess/universal-engine/pull/153#issuecomment-8223567284)
at `5753d3c0c9b996b18f4fe6e9819bcdd72fdfb8f3`.
The maintainer [approved LC-111-01–03 A](https://github.com/GProcess/universal-engine/pull/153#issuecomment-8223646977).
[Task 111](decisions/111-local-control.md) [closed](https://github.com/GProcess/universal-engine/pull/154#issuecomment-8225093927)
at `342893b2d17d95f2430af78a2b6d63e2ac8a375e`.
The maintainer [approved CP-112-01–04 A](https://github.com/GProcess/universal-engine/pull/154#issuecomment-8225202064).
[Task 112](decisions/112-checkpoint.md) records explicit checkpoint and recovery rules.
[Task 112 qualified and closed](https://github.com/GProcess/universal-engine/pull/156#issuecomment-8227759521)
at `e447048fac5a3d0d9380790153d3333185c36b6a`.
The maintainer approved [OPT-A–OPT-D, issue #157](https://github.com/GProcess/universal-engine/issues/157)
before Task 113. [Optimization qualification and closure](https://github.com/GProcess/universal-engine/pull/158#issuecomment-8229922849)
at `e53a7247902406f56ccaf3bf01b48ed3e188a62e`.
No broader changed-candidate evidence transfer is authorized without
its own qualified proof.
The maintainer approved [SV-113-01–05 A](https://github.com/GProcess/universal-engine/issues/159).
[Task 113](decisions/113-service-integration.md) [closed](https://github.com/GProcess/universal-engine/pull/160#issuecomment-8232951092)
at `e7e7ca4611ba52799285b61b5e5646ddf0594b6a`.
The [Task 114 decisions](decisions/114-two-host-operation.md) cover
the optional SDK example, in-memory credentials and the hosted test pair.
Check [issue 161](https://github.com/GProcess/universal-engine/issues/161)
and the actual PR for current evidence. Installed repetitions remain
in Task 117. [Task 114 closed](https://github.com/GProcess/universal-engine/pull/162#issuecomment-8236437329)
at `eff496912618606c1fdc119dd8967ef1dcbbe29a`.
The maintainer approved [IR-115-Q01 A](https://github.com/GProcess/universal-engine/issues/163#issuecomment-8236884635)
for Task 115. See the [interruption and recovery scope](decisions/115-interruption-recovery.md)
and [Task 115 closure](https://github.com/GProcess/universal-engine/pull/164#issuecomment-8250799202)
at `64a7446fb097a86ecadba4394261782b193f25c7`.
The maintainer approved [SR-116-Q01 A](https://github.com/GProcess/universal-engine/issues/165#issuecomment-8251196000)
for [Task 116](decisions/116-security-resources.md) measurements only.
[Task 116 qualified and closed](https://github.com/GProcess/universal-engine/pull/166#issuecomment-8254099178)
at `eedff1470ee8ceaa47ab8022704a06b676a32c70`.
[SEC-STRATEGY C qualification and closure](https://github.com/GProcess/universal-engine/pull/167#issuecomment-8254154335)
followed at `950cd910ca3f3fc64a8f84012f0a6b9e0545fca6`.
The maintainer approved [IM-117-01 A and IM-117-Q01 A](https://github.com/GProcess/universal-engine/issues/168#issuecomment-8254249883)
for [Task 117](decisions/117-installation-migration.md).
[Task 117 closed](https://github.com/GProcess/universal-engine/pull/169#issuecomment-8258484701)
at `c94a46485ecda0b251b2b37b73c54598759878e7`.

The maintainer approved [IQ-118-01 A and IQ-118-Q01 A](https://github.com/GProcess/universal-engine/issues/170#issuecomment-8259342414).
[Task 118 and M11 qualification](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8260824639)
closed at `308f23c914575cd5c7b2c8182dffab4d6b05d4a4`.
Following specific maintainer approval, [v1.3.0](https://github.com/GProcess/universal-engine/releases/tag/v1.3.0)
was published as the latest stable release on 2026-12-31.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/171#issuecomment-8262505110)
verifies the exact tag and all 22 uploaded assets against the approved manifest.
The four M11 audit refs were retained until the verified cleanup below.
The [M11 documentation closure](https://github.com/GProcess/universal-engine/pull/172#issuecomment-8281277627)
is integrated at `2815beb0c558769a06c2ef3907bfdd25e74d287d`.
On 2027-01-01 the maintainer approved [M12-P01–P06](decisions/m12-task-plan.md),
[Tasks 119–130 and M12-E01–E14](../docs/roadmap.md#185-m12---universal-development-and-toolkit).
The [planning gate](https://github.com/GProcess/universal-engine/pull/173#issuecomment-8281389981)
is qualified and integrated at `bb60449f74566b5c792977e4d379b39991af5b5d`.
[Task 119 preflight](decisions/119-development-toolkit-preflight.md)
[closed](https://github.com/GProcess/universal-engine/pull/174#issuecomment-8281488503)
at `43245ce860ff19b637e7ddf3af2cbf4f0e0191a4`.
On 2027-01-01 the maintainer approved PW-120-01/02 A and TK-121-01/02 A.
On 2027-01-01 the maintainer approved PW-120-03/04 A and TK-121-03/04 A.
[Task 120](decisions/120-project-workspace-contracts.md) and
[Task 121](decisions/121-toolkit-foundation.md) closed with M12-E02 and
M12-E03 at `1e34c3532aa4fdec9312d15a0a81c946121f0278`.
[PR qualification](https://github.com/GProcess/universal-engine/pull/176#issuecomment-8287012826)
and [main closure](https://github.com/GProcess/universal-engine/pull/176#issuecomment-8287538397)
each verified six full workflows, 62 jobs and thirteen inner archives.
The maintainer authorized retirement of all non-main branches on 2027-01-01.
The [full-history backup](https://github.com/GProcess/universal-engine/actions/runs/53178700790)
restored all six original heads and preserved ten commits unique to the
five audit branches. Bundle SHA-256
`1162881fece5a8e444d02c284e1e8d03b322f8de948c2da8e8dbeeb499c70067`.
The [guarded cleanup](https://github.com/GProcess/universal-engine/actions/runs/53178858766)
retired the five audit branches and the temporary maintenance ref atomically.
Only protected main remained at the same commit.

[Task 122](decisions/122-tool-integration.md) and M12-E04 closed at
`46f5b71694ef7aa1f76045e2fc3b8766bc02103f` under TI-122-01–06.
The [original integration](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303847780)
failed two Linux jobs. The [correction](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304304418)
and [main closure](https://github.com/GProcess/universal-engine/pull/179#issuecomment-8304839203)
each passed six full workflows, 62 jobs and independent audits of seven
original artifacts and thirteen inner archives. Hosted evidence covers
fresh destinations for destructive cases. Do not infer universal Linux
leaf reuse after cgroup.kill.

On 2027-01-02 the maintainer approved [BT-123-01–04 A and GD-124-01–03 A](https://github.com/GProcess/universal-engine/pull/178#issuecomment-8303532029).
[Task 123](decisions/123-build-test-integration.md) and
[Task 124](decisions/124-source-control-diagnostics.md) may proceed
independently. On 2027-01-02 the maintainer also
[approved BT-123-05 A and GD-124-04 A](https://github.com/GProcess/universal-engine/pull/180#issuecomment-8305004964).
The first joint increment covers private result validation and Git
observation consistency. Continue with the trusted evidence source and
admitted adapters, then supervised qualification and installed consumers.
M12-E05 and M12-E06 remain open. Keep the 1.3.0 identity.
M13–M15 remain prospective. No future publication is authorized.

## Earlier milestones and historical decisions

[Round 46 — Flow Control and Failure Semantics](decisions/049-flow-control.md)
was approved and qualified. [Task 050](https://github.com/GProcess/universal-engine/pull/39)
and M04 are closed. The maintainer successfully completed the consolidated
local MSVC qualification and published
[v0.3.0](https://github.com/GProcess/universal-engine/releases/tag/v0.3.0)
on 2026-12-21, at the exact qualified commit
e2a6d1daa8b5b7b6119cc55ae3b3456f5d28cc1e, with nine verified archives
and nine SHA-256 sidecars. The local tag synchronization was reported
successful. The publication procedure is recorded in
[WORKFLOW.md, section 6.1](WORKFLOW.md#61-maintainer-local-official-publication).

The [complete M05 task plan](decisions/m05-task-plan.md) and
[Round 47 — Native C ABI Foundation](decisions/051-native-c-abi-foundation.md)
were approved and the planning gate was qualified on main at
2ed07bf2a57ff7cf4430e6d0ea8e851aa3e7c2b6 (PR 42). Task 051 establishes
the initial [C ABI foundation](../docs/native-c-abi.md), subject to its
actual integration and qualification evidence (PR 43). Task 051 closed.
[Round 48 — ABI Compatibility and Negotiation](decisions/052-abi-compatibility-negotiation.md)
was approved. Task 052 implements the [ABI negotiation adapter](../docs/abi-compatibility.md),
qualified and closed (PR 44).
[Round 49 — Extension Discovery, Metadata and Trust](decisions/053-extension-discovery-trust.md)
was approved. Task 053 implements [owned metadata and trust evaluation](../docs/extension-discovery.md),
qualified and closed (PR 45).
[Round 50 — Extension Dependencies](decisions/054-extension-dependencies.md)
was approved. Task 054 implements [dependency planning](../docs/extension-dependencies.md),
qualified and closed (PR 46).
[Round 51 — Native Extension Loading](decisions/055-native-extension-loading.md)
was approved. Task 055 implements [native loading](../docs/native-extension-loading.md),
qualified and closed (PR 47).
[Round 52 — Extension Activation](decisions/056-extension-activation.md)
was approved. Task 056 implements [controlled activation](../docs/extension-activation.md),
[qualified and closed (PR 48)](https://github.com/GProcess/universal-engine/pull/48#issuecomment-7929323582).
[Round 53 — Contribution Publication and Invocation](decisions/057-contribution-publication-invocation.md)
was approved. Task 057 implements [native publication and invocation](../docs/extension-publication.md),
[qualified and closed (PR 49)](https://github.com/GProcess/universal-engine/pull/49#issuecomment-7930312777).
[Round 54 — Extension Lifetime and Removal](decisions/058-extension-lifetime-removal.md)
was approved. Task 058 implements [controlled native lifetime and removal](../docs/extension-lifetime.md),
[qualified and closed (PR 50)](https://github.com/GProcess/universal-engine/pull/50#issuecomment-7931290651).
[Round 55 — Controlled Extension Replacement](decisions/059-controlled-extension-replacement.md)
was approved. Task 059 implements [controlled replacement](../docs/extension-replacement.md),
[qualified and closed (PR 51)](https://github.com/GProcess/universal-engine/pull/51#issuecomment-7932213517).
[Round 56 — Native Extension and Integration Qualification](decisions/060-native-extension-integration-qualification.md)
was approved. Task 060 implements the [integrated M05 qualification](../docs/native-extension-integration-qualification.md)
and advances the development candidate to 0.4.0.
[Task 060 and M05 qualified and closed](https://github.com/GProcess/universal-engine/pull/52#issuecomment-7933026842).
Maintainer-local qualification and explicit publication approval were
recorded in PR 52. The official stable
[v0.4.0 release](https://github.com/GProcess/universal-engine/releases/tag/v0.4.0)
was published on 2026-12-22 at the qualified commit
e984577a6225b0437054d3b372e18eb7e2752d44, with nine verified archives
and nine SHA-256 sidecars. See the
[publication receipt](https://github.com/GProcess/universal-engine/pull/52#issuecomment-7946517113).
Local synchronization was reported successful.

The maintainer approved the [complete M06 task plan](decisions/m06-task-plan.md)
on 2026-12-22, qualified and integrated (PR 53) at
83e408e98c0cdc15e42db19b48f5d22cced15205.
[Round 57 — External Process Foundation](decisions/061-external-process-foundation.md)
was approved. Task 061 implements the optional
[trusted process adapter](../docs/external-process.md), subject to actual
integration and qualification. [Task 061 qualified and closed (PR 54)](https://github.com/GProcess/universal-engine/pull/54#issuecomment-7950117061).
[Round 58 — Boundary Representation and Local Transport](decisions/062-boundary-local-transport.md)
was approved. Task 062 implements
[boundary representation and local transport](../docs/boundary-representation.md),
[qualified and closed (PR 55)](https://github.com/GProcess/universal-engine/pull/55#issuecomment-7953016006).
[Round 59 — External Process Integration](decisions/063-external-process-integration.md)
was approved. Task 063 implements
[external process integration](../docs/external-session.md),
[qualified and closed (PR 56)](https://github.com/GProcess/universal-engine/pull/56#issuecomment-7956942281).
[Round 60 — Isolation Contracts and Admission](decisions/064-isolation-contracts-admission.md)
was approved and [qualified and closed (PR 57)](https://github.com/GProcess/universal-engine/pull/57#issuecomment-7960568238).
The maintainer approved [Round 61 — Windows Isolation Backend](decisions/065-windows-isolation-backend.md).
[Task 065 qualified and closed (PR 59)](https://github.com/GProcess/universal-engine/pull/59#issuecomment-7967989954).
The maintainer approved [Round 62 — Linux Isolation Backend](decisions/066-linux-isolation-backend.md)
conditional on Task 065 closure; the condition is satisfied. Task 066
implements the [optional Linux native profile](../docs/linux-native-isolation.md),
including controlled single-commit execution, native limits, and pidfd
supervision. [Task 066 qualified and closed (PR 60)](https://github.com/GProcess/universal-engine/pull/60#issuecomment-7970118129).
The maintainer approved [Round 63 — Resource Control and Failure Containment](decisions/067-resource-control-failure-containment.md).
[Task 067 qualified and closed (PR 61)](https://github.com/GProcess/universal-engine/pull/61#issuecomment-7972271346).
The maintainer approved [OPT-01–OPT-12](workflow-optimization.md) on 2026-12-23.
[Workflow optimization qualified and closed (PR 62)](https://github.com/GProcess/universal-engine/pull/62#issuecomment-7995986010).
The maintainer conditionally approved [Round 64 — Local Multi-Instance Interaction](decisions/068-local-multi-instance.md); the condition is satisfied. [Task 068 qualified and closed (PR 63)](https://github.com/GProcess/universal-engine/pull/63#issuecomment-7998849280).
The maintainer approved [Round 65 — Remote Distributed Interaction](decisions/069-remote-distributed-interaction.md) conditional on Task 068 closure; the condition is satisfied.
[Task 069 qualified and closed (PR 64)](https://github.com/GProcess/universal-engine/pull/64#issuecomment-8004821466).
The maintainer approved [Round 66 — Isolation and Distributed Interaction Qualification](decisions/070-isolation-distributed-qualification.md) on 2026-12-23.
[Task 070 and M06 qualification closed (PR 65)](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8006048655).
[v0.5.0 is officially published](https://github.com/GProcess/universal-engine/releases/tag/v0.5.0)
at fda5ce13b3c262d797fac56f99ef3cb2acbcc460; all 18 remote asset digests,
exact tag and stable/latest status were independently verified in the
[publication receipt](https://github.com/GProcess/universal-engine/pull/65#issuecomment-8008011861).
The maintainer approved [AUTO-01–AUTO-06](decisions/release-automation.md),
the [M07 task plan](decisions/m07-task-plan.md) (071–080) and fundamental
typed composition (option C) on 2026-12-23. The plan is recorded in the
[roadmap](../docs/roadmap.md). Release qualification is remote-first with
conditional local evidence; delegated GitHub Actions publication remains
an unqualified candidate, with a minimal CLI fallback. No future release
is authorized. [PR 66 is fully qualified and closed](https://github.com/GProcess/universal-engine/pull/66#issuecomment-8009073234).
The condition on [Round 67 approval CMP-67-01–12](https://github.com/GProcess/universal-engine/pull/66#issuecomment-8008597283)
is satisfied. The maintainer subsequently approved [exact-tree integration
qualification](decisions/integration-equivalence.md) before Task 071.
[Policy qualification closed (PR 67)](https://github.com/GProcess/universal-engine/pull/67#issuecomment-8010027280).
[Round 67 — Composition Contracts](decisions/071-composition-contracts.md)
is approved. [Task 071 qualified and closed (PR 68)](https://github.com/GProcess/universal-engine/pull/68#issuecomment-8012975456),
including the first successful live integration equivalence (23 full-matrix
jobs avoided). The maintainer approved INT-01 and [Round 68 — Dynamic Data
and Sequence Composition](decisions/072-sequence-composition.md).
[Task 072 qualified and closed (PR 69)](https://github.com/GProcess/universal-engine/pull/69#issuecomment-8014000894).
The maintainer approved [Round 69 — Conditional Control and Repetition](decisions/073-structured-control.md).
[Task 073 qualified and closed (PR 70)](https://github.com/GProcess/universal-engine/pull/70#issuecomment-8020889780).
The maintainer approved [Round 70 — Reusable Recursive Composition](decisions/074-recursive-composition.md).
[Task 074 qualified and closed (PR 71)](https://github.com/GProcess/universal-engine/pull/71#issuecomment-8022744700).
The maintainer approved [Round 71 — Custom Extension Points](decisions/075-custom-extension-points.md).
[Task 075 qualified and closed (PR 72)](https://github.com/GProcess/universal-engine/pull/72#issuecomment-8023495739).
The maintainer approved [Round 72 — Extension-provided Loading](decisions/076-extension-loading.md).
[Task 076 qualified and closed (PR 73)](https://github.com/GProcess/universal-engine/pull/73#issuecomment-8027041658).
The maintainer approved [Round 73 — Extension-provided Execution](decisions/077-extension-execution.md).
[Task 077 qualified and closed (PR 74)](https://github.com/GProcess/universal-engine/pull/74#issuecomment-8028070981).
The maintainer approved [Round 74 — Extension-provided Interaction](decisions/078-extension-interaction.md).
[Task 078 qualified and closed (PR 75)](https://github.com/GProcess/universal-engine/pull/75#issuecomment-8029132295).
The maintainer approved [Round 75 — Extension-provided Authority](decisions/079-extension-authority.md).
[Task 079 qualified and closed (PR 76)](https://github.com/GProcess/universal-engine/pull/76#issuecomment-8030026301).
The maintainer approved [Round 76 — Integrated M07 Qualification](decisions/080-integrated-m07.md).
[Task 080 and M07 technically qualified and closed](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8031774644).
The official [v0.6.0 release](https://github.com/GProcess/universal-engine/releases/tag/v0.6.0) was published on 2026-12-24
at `dcd04c23f39d92099d65d033941453fc4ea08e94`; the
[publication receipt](https://github.com/GProcess/universal-engine/pull/77#issuecomment-8032390481) verifies all 18 original asset digests.
The maintainer approved the [complete M08 task plan](decisions/m08-task-plan.md)
(081–090) on 2026-12-24. After planning-gate integration, resume Task 081 —
Operational Coverage and Gap Audit. Preserve existing decisions and
applicable evidence; detailed material choices remain separately approved.
No future release is authorized.
[Task 081 coverage and gap ledger](decisions/081-operational-coverage-audit.md)
records the pinned operational coverage, historical scenario reconciliation
and open V1 closure items G01–G10. After its qualification/integration,
resume Task 082 — Architecture, Minimality and Dependency Audit (G01).
No product or contract change is included.
[Task 081 qualified and closed](https://github.com/GProcess/universal-engine/pull/79#issuecomment-8032766985).
[Task 082 architecture, minimality and dependency audit](decisions/082-architecture-minimality-audit.md)
records the exact structural graph, SDK independence, G01 disposition
and security boundary inventory. After its qualification/integration,
resume Task 083 — Security, Privacy and Failure Containment Qualification
(G02/G03). No material security change is authorized by the audit.
[Task 082 qualified and closed](https://github.com/GProcess/universal-engine/pull/80#issuecomment-8033232850).
[Task 083 security qualification](decisions/083-security-privacy-qualification.md)
adds targeted security controls to existing tests, with independent
Linux privacy and sanitizer evidence. [Task 083 qualified and closed](https://github.com/GProcess/universal-engine/pull/81#issuecomment-8034295380)
closes G02/G03 and representative Q-28.
[Task 084 platform qualification](decisions/084-platform-qualification.md)
records G04/Q-29 evidence across the tested Windows/Linux profiles.
[Task 084 qualified and closed](https://github.com/GProcess/universal-engine/pull/82#issuecomment-8034536304).
[Task 085 performance qualification](decisions/085-resource-performance-qualification.md)
records current reference measurements and expanded benchmark coverage.
[Task 085 qualified and closed](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035539190) closes G05 and representative Q-30.
The [maintainer-approved V1 quality amendment](https://github.com/GProcess/universal-engine/pull/83#issuecomment-8035435346) is recorded in the
[amended M08 plan](decisions/m08-task-plan.md#approved-v1-quality-amendment)
and canonical roadmap. The [planning amendment is qualified](https://github.com/GProcess/universal-engine/pull/84#issuecomment-8035705122).
[Task 086.1 audit](decisions/086-1-codebase-repository-audit.md) records
the exact inventory and F001–F014 findings, including the divergent
Task 071 branch retained until current regression controls and explicit
cleanup approval. [086.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/85#issuecomment-8036416023).
[Task 086.2 refactoring candidate](decisions/086-2-code-file-refactoring.md)
records F002/F003 extraction, actual targeted regression and paired
session measurements. [086.2 qualified and closed](https://github.com/GProcess/universal-engine/pull/86#issuecomment-8037899386).
[Task 086.3 build and tooling refactoring](decisions/086-3-build-tooling-refactoring.md)
records the F004–F006, F011 and F014 refactoring and actual focused
controls. [086.3 qualified and closed](https://github.com/GProcess/universal-engine/pull/87#issuecomment-8040099484).
[Task 086.4 quality and regression assurance](decisions/086-4-quality-regression-assurance.md)
records permanent installed-header, composition, lifecycle and malformed
input controls. [086.4 qualified and closed](https://github.com/GProcess/universal-engine/pull/88#issuecomment-8044670011).
The maintainer approved API-0865-01–03; [086.5 stabilization](decisions/086-5-api-contract-stabilization.md)
records the exact installed inventory, source stability boundary and
naming exception. [086.5, Task 086 and G06 qualified and closed](https://github.com/GProcess/universal-engine/pull/89#issuecomment-8045929060).
[Task 087.1 binary and wire inventory](decisions/087-1-binary-wire-inventory.md)
records the exact C ABI, wire/schema and native profile boundaries,
actual layout and export observations and 087.2 policy proposals.
[087.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/90#issuecomment-8046143536).
The maintainer approved ABI-087-01–03; [087.2–087.3 policy and qualification](decisions/087-2-3-compatibility-qualification.md)
combines the approved compatibility policy and necessary executable
qualification controls. [087.2, 087.3, Task 087 and G07 qualified and closed](https://github.com/GProcess/universal-engine/pull/91#issuecomment-8047205781).
[088.1 distribution inventory](decisions/088-1-distribution-inventory.md)
records the exact main profiles, dependencies and findings 088.1-F01–F03.
[088.1 qualified and closed](https://github.com/GProcess/universal-engine/pull/92#issuecomment-8047293547).
[088.2 installation and compatibility](decisions/088-2-installation-compatibility.md)
records the hosted matrix and independent relocated consumer controls.
[088.2 qualified and closed](https://github.com/GProcess/universal-engine/pull/93#issuecomment-8047371484).
[088.3 supply chain](decisions/088-3-supply-chain.md) records the approved
private GitHub reporting policy, scoped SBOM and dependency controls.
[088.3 qualified and closed](https://github.com/GProcess/universal-engine/pull/94#issuecomment-8048600902).
[088.4 provenance and reproducibility](decisions/088-4-provenance.md)
records the exact archive receipts, byte comparisons and F03 limits.
[088.4, Task 088 and G08 qualified and closed](https://github.com/GProcess/universal-engine/pull/95#issuecomment-8048892083).
[089.1 documentation audit](decisions/089-1-documentation-audit.md) records
the inventory and first reader-oriented navigation increment. Continue the
remaining 089.1 semantic review. The [documentation layout candidate](decisions/089-1-documentation-layout.md)
implements shared installed paths, profile-specific entry points and
relative link controls. Require full qualification and independent archive
audit before claiming closure of its packaging findings. Carry remaining
088.1-F01/F02 obligations through 089.4. No publication authorized.
The maintainer approved [CI critical-path optimization](decisions/ci-critical-path-optimization.md)
on 2026-12-25.
[089.1 layout main qualification closed](https://github.com/GProcess/universal-engine/pull/97#issuecomment-8050399440).
[Clang optimization main qualification closed](https://github.com/GProcess/universal-engine/pull/98#issuecomment-8059088455).
[Windows distribution main qualification closed](https://github.com/GProcess/universal-engine/pull/99#issuecomment-8062568189).
[Options/benchmark main qualification closed](https://github.com/GProcess/universal-engine/pull/100#issuecomment-8063273356).
[Linux distribution main qualification closed](https://github.com/GProcess/universal-engine/pull/101#issuecomment-8063608580).
[Historical-context classifier main qualification closed](https://github.com/GProcess/universal-engine/pull/102#issuecomment-8064161467).
[Historical annotations and CI experiment closed](https://github.com/GProcess/universal-engine/pull/103#issuecomment-8064359673).
[Historical impact logs confirmed](https://github.com/GProcess/universal-engine/pull/103#issuecomment-8064560976).
[Architecture, native and dynamic review qualified](https://github.com/GProcess/universal-engine/pull/104#issuecomment-8064891682).
[Execution through composition review qualified and integrated (PR 105)](https://github.com/GProcess/universal-engine/pull/105#issuecomment-8065154453).
[SDK terminology and installed navigation qualified (PR 106)](https://github.com/GProcess/universal-engine/pull/106#issuecomment-8065631242).
The earlier [visual review requirement](decisions/089-1-documentation-audit.md#installed-documentation-review-and-independent-next-work) is addressed by the actual renders and PR 117 receipt below.
[089.2 documented SDK quickstart qualified (PR 107)](https://github.com/GProcess/universal-engine/pull/107#issuecomment-8066291047).
[089.2 API/ABI reference navigation qualified (PR 108)](https://github.com/GProcess/universal-engine/pull/108#issuecomment-8066877375).
[Technical Markdown policy fully qualified (PR 109)](https://github.com/GProcess/universal-engine/pull/109#issuecomment-8067409555).
[Measured technical documentation experiment and 18 member families qualified (PR 110)](https://github.com/GProcess/universal-engine/pull/110#issuecomment-8067495752).
[089.2 conversion member reference qualified (PR 111)](https://github.com/GProcess/universal-engine/pull/111#issuecomment-8067577583).
[089.2 contract and contribution reference qualified (PR 112)](https://github.com/GProcess/universal-engine/pull/112#issuecomment-8067729327).
[089.2 execution and composition qualified (PR 113)](https://github.com/GProcess/universal-engine/pull/113#issuecomment-8067873293).
[089.2 complete 84-header reference inventory and protocol navigation qualified (PR 114)](https://github.com/GProcess/universal-engine/pull/114#issuecomment-8068374058).
The inventory covers 84/84 public C++ header families.
[089.3 guided installed examples qualified (PR 115)](https://github.com/GProcess/universal-engine/pull/115#issuecomment-8068541676).
[089.4 independent SDK journey](decisions/089-4-independent-sdk-journey.md)
records the actual archive-based Linux GCC consumer and runtime checks,
including a native isolation environment refusal. Preserve that historical
observation separately from the later successful hosted native evidence.
[Exact-current Distribution 315 final receipt](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069721867)
records all 16 successful jobs and the independent final audit of nine
archives; the [declaration review](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069744203)
checks 387 detailed declarations. The [actual 181-diagram review](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8069971476)
identifies two readability corrections, both [rendered and qualified in PR 117](https://github.com/GProcess/universal-engine/pull/117#issuecomment-8070175108).
[Authorized remote branch cleanup completed](https://github.com/GProcess/universal-engine/pull/116#issuecomment-8070019530).
[089.1–089.4 closure reconciliation](decisions/089-1-4-pre-rc-closure.md)
records the exact retained evidence, final documentation correction and
unpublished release-note scope. [089.1–089.4 qualified and closed](https://github.com/GProcess/universal-engine/pull/118#issuecomment-8070361559).
The maintainer approved [RC-0895-01](decisions/089-5-rc-identity.md).
[RC implementation and PR qualification](https://github.com/GProcess/universal-engine/pull/119#issuecomment-8071006252)
integrated at 733d3c7413256d4fedce45cad234e5e9f038d3bd. Preserve its
original exact-main results separately from the next candidate.
[RC-0895-02](decisions/089-5-openssl-maintenance.md) is approved: refresh
the Windows LTS qualification input, retain Ubuntu security-patched
packages, and requalify before finalizing the RC supply-chain receipt.
RC-0895-03 supersedes unsigned MSI sourcing with authenticated official
source builds and exact same-run qualification kit handoff.
[PR 120](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074526434)
closed 089.5, Task 089 and G09 at `576ad8151d872be1d713206dd9b59d37eb2037c3`.
The [approved](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074601813)
[v1.0.0-rc.1 prerelease](https://github.com/GProcess/universal-engine/releases/tag/v1.0.0-rc.1)
was published on 2026-12-25. The [publication receipt](https://github.com/GProcess/universal-engine/pull/120#issuecomment-8074715743)
confirms all 18 files. The stable release at that point was v0.6.0.

[090.1 review and 090.2 dispositions](decisions/090-1-2-rc-review.md)
cover the published candidate and the documentation corrections.
[Both gates closed](https://github.com/GProcess/universal-engine/pull/121#issuecomment-8074826616)
at `d12fefa905b1d2e52c76d45960fcedca33a3bd6a`.
The maintainer approved [FINAL-0903-01](https://github.com/GProcess/universal-engine/pull/121#issuecomment-8075774564)
on 2026-12-25. [090.3 technical acceptance](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8076806397)
qualified the 1.0.0 identity with unchanged API, ABI, wire and schema
contracts. Following [separate publication approval](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8077283141),
[v1.0.0](https://github.com/GProcess/universal-engine/releases/tag/v1.0.0)
was published as the latest stable release on 2026-12-26 at
`89a7959a9281b7057fd8601e2a813a7c0ce54ccd`.
The [publication receipt](https://github.com/GProcess/universal-engine/pull/122#issuecomment-8087128703)
confirms all 18 public files and closes 090.4, Task 090, G10, M08 and
the V1 roadmap. The tag and published files retain the qualified snapshot.

No private repository is required to resume new development. Historical migration and retirement considerations: [MIGRATION.md](MIGRATION.md).
