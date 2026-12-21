# Round 49 — Extension Discovery, Metadata and Trust

Approved by the maintainer on 2026-12-21. Task 053, M05.

| ID | Approved decision |
| --- | --- |
| EXT-49-01 | Optional discovery, metadata and trust evaluation separate from native loading; no mandatory global registry or service. |
| EXT-49-02 | Reuse ExtensionId and SVersion; separate logical identity, implementation version, metadata schema and ABI versions. |
| EXT-49-03 | Explicit host-selected candidates, no implicit scan, native load, extension execution or network access. |
| EXT-49-04 | Format-independent metadata contract; initial minimal versioned external declaration, no universal manifest requirement. |
| EXT-49-05 | Strict validation of fields, versions, identities, sizes and cardinalities; explicit resource limits. |
| EXT-49-06 | Owned validated metadata, borrowed views with explicit lifetime. |
| EXT-49-07 | Distinguish declared provenance/integrity from host-established evidence; explicitly bind to content identity, not name or path alone. |
| EXT-49-08 | Explicit host-owned policy, Approved/Denied/Undetermined, fail closed without sufficient evidence or policy. |
| EXT-49-09 | Decision associated with exact evaluated candidate and evidence, not a generic path loading permit; Task 055 must preserve binding through load. |
| EXT-49-10 | No implicit authority, activation or contribution publication; dependency resolution and native loading remain Tasks 054 and 055. |
| EXT-49-11 | No untrusted native execution without effective confinement; no proprietary crypto, mandatory PKI, marketplace, network service or fictional sandbox. |
| EXT-49-12 | Positive, negative, resource-limit, malformed, contradictory evidence and refusal tests, installed SDK, relevant benchmarks and full pre/post qualification. |

Initial representation: canonical bounded five-line external declaration
and format-independent typed factory. Host-observed metadata and SHA-256
are trusted inputs, not computed or authenticated by this mechanism.
No authorization to load a path is created. See the
[implementation contract](../../docs/extension-discovery.md).
