# System Provider specification

**DD002** · Approved portable contract · Task 009 pending integration

The synchronous C++23 interface in `<universal/system_provider.hpp>` serves the environment
of the running provider. Methods have no resource argument. They perform local reads without
remote queries, DNS lookup, privilege elevation, or implicit access to a physical host.
Virtualized environments can expose different views for different metrics. The contract gives
no isolation guarantee.

## Operations and fields

All six identifiers are approved for v0.1.0. Methods return the portable
[`Result<T>`](core-contracts.md#portable-c-contract) with the following success payloads.

| Identifier | Method and payload | Fields and validity |
| --- | --- | --- |
| `system.os.read` | `read_os()` · `OsInfo` | Required OS family, name, and native OS architecture. Optional published OS version. OS identity is distinct from kernel identity, and native OS architecture can differ from process architecture. |
| `system.cpu.read` | `read_cpu()` · `CpuInfo` | Positive `std::uint32_t` online logical processor count visible to the system. Optional model and optional reliable positive `std::uint32_t` physical core count. Counts express neither quota nor affinity nor guaranteed concurrency. Topology and frequency are outside this contract. |
| `system.memory.read` | `read_memory()` · `MemoryInfo` | Positive `std::uint64_t total_bytes` of usable physical memory. `std::uint64_t available_bytes` is the system availability metric, from zero through total inclusive. `MemoryAvailabilityMethod` must be `immediately_reusable` or `estimated_without_swapping`. Process limits and derived percentages are outside this contract. |
| `system.uptime.read` | `read_uptime()` · `std::chrono::milliseconds` | Nonnegative elapsed system uptime including suspend. Zero is valid. Daemon lifetime is outside this contract. |
| `system.hostname.read` | `read_hostname()` · `std::string` | Local name as supplied by the system, including any suffix. It carries no proof of identity. |
| `system.info.read` | `read_info()` · `SystemInfo` | UTC start time, monotonic elapsed duration, and the five typed section results. See [aggregation](#aggregation). |

All text is owned, nonempty UTF-8 when present. Producers validate external text and encoding,
and use the shared validators before returning individual successes. The validators check
structural and numeric invariants, including nonempty text. Native parsing, input bounds, and
platform-specific source selection belong to Task 010. Use `std::optional` for legitimate
absence, including when a published version is unknown. A real failure reading an optional field
fails its section.

Preserve known errors and native details. Use `unavailable` for a malformed measurement when
there is no more precise cause, `unsupported` for an operation the provider does not supply, and
`internal_error` for a confirmed recoverable engine defect. Reads do not clamp values, retry,
or substitute sentinel values.

## Trust boundary

The future runtime must authorize every effect before provider activation or invocation as
described in the [authorization sequence](../security/architecture.md#authorization-and-discovery).
A runtime denial produces zero reads. The trusted C++ interface relies on its caller for that
decision. A native OS denial during a previously authorized read can be a section error. Partial
reports are permitted only after authorization for every effect. Apply the
[diagnostic disclosure rules](core-contracts.md#disclosure-and-diagnostics) at public boundaries.

## Aggregation

`SystemProvider::read_info()` records a UTC start as
`std::chrono::sys_time<std::chrono::milliseconds>`. A separate `std::chrono::steady_clock`
measurement supplies a nonnegative elapsed duration in whole milliseconds. The reads sample
sequentially and can observe changes in system state during the report.

Each normal call invokes the five virtual reads once in table order, continuing after expected
section failures. It revalidates successful measurements using the shared validators. There is
no cache, automatic logging, background work, or exception translation. Callers must serialize
use of an instance unless its implementation explicitly guarantees concurrent use.

An error retains its original code, native detail, existing message, and nearest operation.
When operation context is absent, aggregation attempts to attach the section's identifier through
DD001. Failure to attach context leaves the cause intact.

| Successful sections | Outer result | Report completeness |
| --- | --- | --- |
| 5 | Success with all five section results | Complete |
| 1–4 | Success with all five section results | Partial |
| 0 | Failure with the first error in fixed order, from the OS section | No report |

Legitimate absence of optional data within a successful section has no effect on completeness.
Only the common aggregation path assembles reports. Read-only section access borrows from a live,
unmoved lvalue report. Each report owns its data independently of the provider and other reports.

## Verification scope

The `system_provider` CTest uses a simulated provider and real clocks. It verifies all 32
success masks, order and count, failure preservation, measurement validation, and time bounds.
Its native denial is simulated. Native acquisition, platform mappings and support, and runtime
authorization require separate verification.
