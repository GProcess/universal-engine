# Extension-provided loading

Task 076 introduces an optional trusted-native loading adapter. A loader
contribution receives bounded package data through a selected versioned
point and returns owned artifact data. It cannot provide a native handle,
admission proof, executable pointer or target instance. The initial
example is a separately compiled trusted static loader extension and an
independent C shared-library target. It is not a new C ABI or package
standard.

```mermaid
flowchart TD
    P["Selected point / live provider"] --> D["Decode package through typed invocation"]
    T["Independent target plan and evidence"] --> D
    D --> H["Hash owned bytes"]
    H --> S["Host-controlled staging"]
    S --> N["Existing protected native preparation"]
    N --> R["Renew provider / target admission"]
    R --> L["Existing native load and ABI negotiation"]
    L --> A["Separately admitted activation / publication"]
    A --> Q["Existing quiescence / lease / retirement"]
```

The `ue.loader.artifact` contract version 1.0.0 has one required
`package` and one required `artifact` value, each of native type
LoaderBytes. The canonical contract, representation, conditions and
declarations are caller-owned stable definitions. The loader point
identity and provider selection are exact and explicit. Invocation
requires complete effect/authority declarations and separate host
invocation admission; it is a trusted-native, no-declared-effects
preparation profile. The target must be explicitly classified as trusted
native. Untrusted targets, unsupported protection and absent policy
refuse, with no in-process fallback.

The package ceiling is 16 MiB + 4096 bytes; the artifact ceiling is the
existing 16 MiB native limit. These constrain interface data, not arbitrary
trusted callback memory use. The example envelope is five bytes
(`UEPK` and version byte 1), four little-endian payload length bytes and
exactly that many payload bytes. No external path is interpreted from
the envelope. The core does not know this format.

ExtensionLoading holds the point and coordinator exclusion gates across
the operation. Host policy independently attests active provider trust
and the applicable lease (static fixture lifetime in the example).
The caller must keep these conditions and all borrowed data valid
through callbacks and native execution; no automatic dynamic lease is
acquired. Self-target origin is refused, but origin itself is not trust.
No nested or automatic loader dispatch is provided.

Before provider execution the host checks the exact next target metadata,
known ABI and independent trust observations. The target policy is
separate. Returned data is independently SHA-256 checked against that
target, then passed only to a trusted host staging operation. The host
owns the destination, must protect its path/ancestry and content and
retain any required staging resources until native release. No default
temporary executable location is supplied. The existing native
preparation verifies protected bytes again. Existing environment,
retention, dependency, trust and ABI gates remain in force; provider
and target admission are renewed within the final native trust check.
The point admission policy is also re-evaluated immediately before
native admission, with the original association still gated. Host
staging owners must release pre-attempt staging resources on refusal;
after an attempted load retain resources as required by native lifetime.
A successful load leaves the target Loaded, not Active or published.
Activation, publication, use and retirement remain separate operations.

Failure records distinguish selection, provider admission, preparation,
integrity, staging, target admission and native phases. Native and
invocation failure details remain available. ProviderCalled and
TargetCodeMayHaveRun distinguish the two boundaries; no rollback or
retry is implied. Trusted callback exceptions follow existing C++
boundary semantics. Unsupported platforms do not introduce a fallback.

Qualification uses independently built C target fixtures, marker checks
for native loading/ABI/activation and actual contribution invocation,
plus tracked lease retirement. The host test stages into a controlled
build directory; this is not production path trust. The paired benchmark
uses seven independent prepared selections versus a fixed directly
checked provider, with the same format, staging, digest and native
admission workload. Setup and verification are outside the measured
operation; timing and allocation executables are separate.

See [Native loading](native-extension-loading.md),
[Extension points](custom-extension-points.md),
[Extension lifetime](extension-lifetime.md) and
[Isolation admission](isolation-admission.md).
