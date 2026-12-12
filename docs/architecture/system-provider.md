# System Provider specification

**DD002** · Approved portable contract · Integrated through PR #5

**DD003** · Approved native implementation · Task 010 integrated through PR #6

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
structural and numeric invariants, including nonempty text. Use `std::optional` for legitimate
absence, including when a published version is unknown. A real failure reading an optional field
fails its section.

Preserve known errors and native details. Use `unavailable` for a malformed measurement when
there is no more precise cause, `unsupported` for an operation the provider does not supply, and
`internal_error` for a confirmed recoverable engine defect. Reads do not clamp values, retry,
or substitute sentinel values.

## Native build and usage

Link the C++ caller to `Universal::SystemNative` and include
`<universal/native_system_provider.hpp>`. The factory returns
`Result<std::unique_ptr<SystemProvider>>` with a non-null owned provider on success. Construction
only creates the object. Measurements begin when the caller invokes a read.

**Link snippet and compilable C++ example** · See the [host guide](../guides/host.md).

```cmake
target_link_libraries(my_target PRIVATE Universal::SystemNative)
```

```cpp
#include <universal/native_system_provider.hpp>

#include <expected>
#include <utility>

universal::Result<universal::SystemInfo> sample_system() {
    auto provider = universal::make_native_system_provider();
    if (!provider) {
        return std::unexpected(std::move(provider).error());
    }
    return (*provider)->read_info();
}
```

| `UNIVERSAL_SYSTEM_NATIVE` | Configure behavior |
| --- | --- |
| `AUTO` (default) | Enables the component on Windows x64 and Linux x64. CMake checks the compiler target without executing target code. |
| `ON` | Requires a compatible target and errors during configure otherwise. |
| `OFF` | Omits the component and its tests. Core, Runtime, CLI, and portable tests remain available. |

CMake rejects other values. `Universal::SystemNative` links publicly to `Universal::Core`.
The CLI links to Core alone. The Windows and Linux API details stay inside the component.

```mermaid
flowchart LR
    accTitle: Native System Provider build dependencies
    accDescr: A C++ caller links to SystemNative, which links to Core. CMake selects the Windows or Linux implementation. The CLI links directly to Core.
    caller["Trusted C++ caller"] --> native["SystemNative"]
    cli["CLI"] --> core["Core"]
    native --> core
    platform["CMake target check"] -->|Selects Windows or Linux source| native
```

## Native sources and bounds

| Section | Windows x64 | Linux x64 |
| --- | --- | --- |
| OS | Family `windows`, name `Windows`, absent version. Use the native machine from [`IsWow64Process2`](https://learn.microsoft.com/en-us/windows/win32/api/wow64apiset/nf-wow64apiset-iswow64process2). | Family `linux` and architecture from [`uname().machine`](https://man7.org/linux/man-pages/man2/uname.2.html). Read `NAME` and optional `VERSION_ID` from [os-release](https://www.freedesktop.org/software/systemd/man/262/os-release.html). |
| CPU | [`GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)`](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-getactiveprocessorcount) and [`GetLogicalProcessorInformationEx(RelationProcessorCore)`](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getlogicalprocessorinformationex). | [`sysconf(_SC_NPROCESSORS_ONLN)`](https://man7.org/linux/man-pages/man3/sysconf.3.html) and [sysfs CPU topology](https://www.kernel.org/doc/html/latest/admin-guide/cputopology.html). |
| Memory | [`GlobalMemoryStatusEx`](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-globalmemorystatusex) supplies `ullTotalPhys` and `ullAvailPhys` in bytes with `immediately_reusable`. | [`/proc/meminfo`](https://man7.org/linux/man-pages/man5/proc_meminfo.5.html) supplies one `MemTotal` and one `MemAvailable`. Convert exact `kB` by multiplying by 1,024 with overflow checks. The method is `estimated_without_swapping`. |
| Uptime | [`QueryInterruptTime`](https://learn.microsoft.com/en-us/windows/win32/api/realtimeapiset/nf-realtimeapiset-queryinterrupttime) gives biased interrupt time including suspend. Divide 100 ns units by 10,000. | [`clock_gettime(CLOCK_BOOTTIME)`](https://man7.org/linux/man-pages/man3/clock_gettime.3.html) includes suspend. Validate the seconds and nanoseconds and check conversion to whole milliseconds. |
| Hostname | [`GetComputerNameExW(ComputerNameDnsHostname)`](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getcomputernameexw) uses at most 1,024 UTF-16 code units including the terminator. Convert explicit lengths with [`WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS)`](https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-widechartomultibyte). | Use the bounded, NUL-terminated `uname().nodename` field. |

AMD64 and `x86_64` are normalized to `x86-64`. Windows reports native ARM64 as `aarch64` when
observed under x64 emulation. Other recognized Linux 64-bit spellings are kept as supplied.
Unknown native architecture fails the OS read. The hostname retains any supplied suffix.
Both platforms leave the CPU model absent.

Windows resolves version-dependent entry points from already-loaded system modules. It checks
`Kernel32` and, for `QueryInterruptTime` when that export is absent, `KernelBase`. Missing
required functions affect only their sections. Missing topology export leaves the core count
absent. Each sized acquisition uses the API's own sizing signal and units followed by one bounded
fill. The processor records must fit within 1,048,576 bytes. Each
[core record](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-processor_relationship)
has one group mask. The provider checks record sizes, alignment, relationships, and disjoint
nonempty masks within each group. The masks must account for the active logical count.

On Linux, `/etc/os-release` takes precedence. Consult `/usr/lib/os-release` only when opening
the first path reports absence. If both are missing, use `Linux` and leave the version absent.
A selected file supplies both fields, with the same defaults when a field is omitted. Parsing
uses ASCII syntax, recognizes unquoted and single- or double-quoted assignments with shell-style
escaping, and evaluates no shell features. The last relevant definition wins even if malformed.
The kernel version and `MemFree` are outside the selected sources.

Linux bounds each OS release or memory file to 65,536 bytes, each CPU list to 4,096 bytes, and all
CPU topology reads together to 1,048,576 bytes including the online list. Limits apply to actual
bytes read. Reads detect excess even for sources reporting zero size and accept complete files
at the limit. Fixed paths use normal symlink resolution. Linux validates UTF-8 directly. Both
platforms reject invalid encoding, embedded NUL, C0, DEL, and C1 controls in returned text.

Linux skips topology discovery above 4,096 logical processors. Within that limit, it checks
`/sys/devices/system/cpu/online` against the logical count and reads each online CPU's
`topology/core_cpus_list`. It falls back to `thread_siblings_list` only when opening the modern
source reports absence. It intersects sibling lists with online CPUs and requires self-membership
and a coherent partition. Sparse ranges need storage proportional to the bounded online list
and the parsed range count. Missing or malformed topology data and inconsistent snapshots leave
the optional core count absent. Read, denial, and budget errors fail the section.

## Native errors

Direct reads validate source data and then apply the shared section validators. Native failures
retain the original `win32` or `posix_errno` cause where the API defines it. Confirmed access
denial gives `permission_denied`. Missing required functionality gives `unsupported`. A supported
source that fails without a more specific classification, a malformed measurement, or an input
limit violation gives `unavailable`. Actual resource shortages, including recoverable allocation
failure, give `resource_exhausted`. Semantic failures attach no native cause. The provider attempts
to add only the nearest approved operation identifier, preserving any existing context and the
original cause if enrichment fails. Diagnostics omit sampled values and raw source contents.

## Trust boundary

The host must authorize every effect before provider activation or invocation as
described in the [authorization sequence](../security/architecture.md#authorization-and-discovery).
A runtime denial produces zero reads. The trusted C++ interface relies on its caller for that
decision. A native OS denial during a previously authorized read can be a section error. Partial
reports are permitted only after authorization for every effect. Apply the
[diagnostic disclosure rules](core-contracts.md#disclosure-and-diagnostics) at public boundaries.
The [DD005 adapter](registry.md) supplies these checks with a host authority and invokes
`read_info()` once. Consuming a report with `std::move(report).redacted()` removes section
diagnostics and replaces failure codes with `unavailable`. Explicit code disclosure retains
known portable codes only. Standalone reads keep their original diagnostics.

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
Its native denial is simulated. When the native target and testing are enabled,
`system_native_integration` requires all five valid direct reads and a complete aggregate in
the running environment. It reports one steady-clock sample per read and one per aggregate in
microseconds. The timings are informational.

`system_native_synthetic` exercises the active platform's private parsing and acquisition
helpers using synthetic inputs and simulated failures. Windows tests cover UTF-16, sizing,
optional entry-point absence, native failures, and multi-group records. Linux tests cover
source precedence, UTF-8 and numeric validation, short reads, limits, and topology coherence.
See the [platform matrix](platforms.md#support-and-validation) for the scope of local evidence.
Additional OS versions, actual x64 emulation, and release qualification require separate
validation.
