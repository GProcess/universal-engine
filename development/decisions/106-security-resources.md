# Task 106 — Application security and resources

The maintainer selected [SR-106-01 A](https://github.com/GProcess/universal-engine/pull/146#issuecomment-8200971678)
on 2026-12-29. Retain the [099 comparison scope](099-interoperability-preflight.md)
and [105 deployment](105-representative-applications.md). No additional child
endpoint, payload trace, persistent observer, permission, API or installed
component. The parser and interpreter remain trusted OS processes. Only
the guest has Wasm isolation. The owner must protect all staged inputs.

## Failure observations

The explicit [qualification](../../cmake/QualifyApplications.cmake) runs
the original staged binaries with their digest checks. The independent
[CLI observer](../../tests/interop/applications.py) first changes a synthetic
target and reads it back. An unsupported target in the request must fail
before entry, with null outputs, unchanged bytes and unchanged directory
inventory. This checks the request boundary. It cannot establish arbitrary
filesystem confinement of trusted native code.

The [session observer](../../tests/interop/ApplicationReview.cpp) uses
the actual selection and execution path. It delegates to the original
policies and can only narrow admission. Each child is observed live.
Both must exit before return, with stable controller handles or descriptors
after warm-up and a successful subsequent session.

| Intervention | Observed boundary required |
| --- | --- |
| Remove the guest offer after parsing or request cancellation | Three leaves, one confirmed child success, no further worker authorization, no output |
| Overflow the sum of two valid measurements | Three leaves, one confirmed success and one confirmed failure |
| Withdraw publication after releasing the native lease | Four leaves and both child successes, denied result |
| Report a synthetic error after the real lease release | Four leaves, unconfirmed cleanup, cleanup failure |

All refusals clear the published length. This is not memory erasure.
Retain the separate endpoint, uncertainty, import, trap, exhaustion,
malformed-input and substitution controls from Tasks 102–105. The
one-shot deployment leaves no application service or polling worker
between commands. No claim about idle power or unrelated processes.

## Measurement contract

Use the [explicit Release trial](../../examples/interop/README.md) with IPO
disabled on GCC Linux and MSVC Windows x64. Exclude one first observation,
then report medians of 15 trials per domain with the same 128 rows and
byte-verified grouped answers. Alternate paired order. No timing threshold.

| Observer | Scope |
| --- | --- |
| CLI | Fresh validation and composition processes including deployment verification, file I/O and JSON. Validation is a startup control. Linux CPU includes waited children. Windows process times cover the host only and can round to zero. |
| Session | Separate child CPU sum through exit. After guest reply sample each process separately, including the long-lived test controller. Linux uses VmHWM and waited-child CPU. Windows uses peak working set, current private commit and process times. Peaks through the sample can miss teardown. |
| [Timing](../../benchmarks/ApplicationBenchmarks.cpp) | Direct algorithm versus complete selected execution with output check. Measure controller CPU in Linux ns or Windows cycles. In a separate pass time session opening, native call, adapter, both round trips and reverse close. Also pack each request independently. Round trips include transport and child work. Packing alone does not isolate OS transport or interpreter time. |
| Tracking | Same operations with a positive allocation control, counting host C++ allocations only. Selected copy bytes use observed frame lengths for the native echo, adapter payload, two input spans per child (request and outer frame) and one reply per child. Exclude metadata, setup, scratch initialization, kernel, Rust and guest internal copies. |

Never add independent medians or resident peaks. Keep coarse standalone
framing measurements from 099 separate. Record actual deployment file
sizes separately from archive comparisons. The worker embeds the guest.
Ordinary packages exclude the test deployment. Installed footprint,
dependency notices and relocation belong to Task 107. Integrated evidence
and publication remain separate gates.
