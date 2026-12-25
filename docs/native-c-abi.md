# Native C ABI Foundation

Task 051, M05. The initial contract is ABI 1.0, independent of
the product release version. Before V1 it is an evolving documented
contract, not a promise of universal binary stability.

## Boundary and scope

The C11/C++23 header `ue/abi/Extension.h` declares a single canonical
producer entry point, `ue_extension_query`. The engine core does not
define that symbol, link a fixture, load arbitrary modules or require a
C compiler when tests and benchmarks are disabled. The header exposes
no STL layout, C++ object, runtime allocator or authority.

```mermaid
flowchart TD
    Host["Trusted consumer with caller-owned output"]
    Query["ue_extension_query / ABI 1.0"]
    Producer["Independently compiled trusted producer"]
    Host -->|"Requested major/minor, capacity, pointer"| Query
    Query --> Producer
    Producer -->|"Status; descriptor only on success"| Host
```

The example is linked to a known shared library at build time.
A native module can execute code during loading, before its query
can be called. A valid ABI response establishes neither trust nor
confinement.

For a dynamically loaded extension, review [discovery and trust](extension-discovery.md)
and [dependency planning](extension-dependencies.md) before
[native loading](native-extension-loading.md). The host checks
[ABI compatibility](abi-compatibility.md) separately. Follow
[activation](extension-activation.md) and [publication](extension-publication.md)
for the transition to callable contributions. Before withdrawing or
replacing them, verify [lifetime and removal](extension-lifetime.md)
and [controlled replacement](extension-replacement.md).

## Binary representation

Initial qualified targets are Windows x64 (MSVC) and Linux x64
(GCC/Clang). The platform's native calling convention and natural
alignment apply. C linkage prevents C++ name mangling; Windows uses
explicit cdecl and import/export macros. On ELF, the export macro
selects default visibility. The producer defines UE_ABI_EXPORT_EXTENSION
for its shared library; a Windows consumer defines UE_ABI_IMPORT_EXTENSION
when linking its import library. Neither is required for static fixtures.
Do not define both. The C++ declaration and function pointer are noexcept.

The descriptor is a naturally aligned 12-byte structure (alignment 4):

| Offset | Field | Type | ABI 1.0 value |
| --- | --- | --- | --- |
| 0 | struct_size | uint32_t | 12 |
| 4 | abi_major | uint32_t | 1 |
| 8 | abi_minor | uint32_t | 0 |

No packing override, serialization, endian conversion or hidden pointer
is used. The C and C++ compile-time layout checks cover the initial
targets; incompatible binary environments require separate qualification.

## Query semantics

The consumer passes the requested major and minor, output capacity
in bytes (uint32_t), and a pointer to a live, writable, naturally aligned
descriptor with storage covering the stated capacity. A smaller stated
capacity may be used for a refusal test with a valid object. A null
pointer is rejected. Other invalid pointers, inaccurate capacity
claims, overlapping incompatible objects and concurrent access to
the same output are outside the contract; no arbitrary-pointer
validation is claimed.

The initial producer accepts exactly ABI 1.0. It checks null output,
then version, then capacity, in that order. On success it writes exactly
the 12-byte prefix and reports its size; additional caller-owned bytes
remain unchanged. Failure leaves valid output unchanged. Future interface
tables and negotiation must establish their compatible prefix and
capacity before accessing new fields; no future layout is inferred.

| Status | Value | Meaning |
| --- | ---: | --- |
| UE_ABI_OK | 0 | Success |
| UE_ABI_INVALID_ARGUMENT | 1 | Invalid argument |
| UE_ABI_INCOMPATIBLE_VERSION | 2 | Unsupported requested version |
| UE_ABI_INSUFFICIENT_CAPACITY | 3 | Output capacity too small |
| UE_ABI_RESOURCE_EXHAUSTED | 4 | Producer resource exhaustion |
| UE_ABI_INTERNAL_ERROR | 5 | Other producer failure |

The query is synchronous, retains no pointer, transfers no allocation
or authority, and has no callbacks. Producer implementation errors
must be translated explicitly: for example, C++ allocation failure
maps to RESOURCE_EXHAUSTED, unexpected internal errors to INTERNAL_ERROR.
C++ exceptions must be caught inside the producer, never cross the ABI.
The simple C fixture has no allocation or native failing operation;
the two producer failure codes do not require artificial failure paths.
Unknown nonzero status is failure, not success. No C++ error category
or platform error object is transferred. The caller owns its storage
and releases it with its own allocator.

## Qualification

The separate C11 producer and C++23 consumer verify layout, function
pointer type, stable status values, null output, each insufficient
capacity, incompatible versions, exact and larger capacity, unchanged
failure output and untouched trailing canaries. Native tests link a
static C fixture; the relocated and extracted SDK tests build a shared
C producer and separately compiled C++ consumer from installed files.
The fixture is not installed as a binary and is not part of ue_core.
The sanitizer presets instrument the C fixture as well as native C++
tests. Initial shared-boundary qualification is not a loader, mixed
compiler matrix, hostile-code sandbox or arbitrary language guarantee.

Paired timing and allocation programs compare equivalent successful
and refused queries to a separately compiled native reference with IPO
disabled. Each call checks its output; timing uses seven samples and
no threshold. The allocation executable uses a positive control and
checks zero C++ operator-new/delete allocations in the measured path.
It does not intercept every C allocator or other runtime. The C fixture
uses only scalar checks and caller-owned assignment. These tests do
not measure dynamic-loading costs or guarantee real-time behavior.

See [SDK integration](sdk-integration.md) and
[implementation architecture](https://github.com/GProcess/universal-engine/blob/main/docs/implementation-architecture.md#93-versioned-c-abi)
for the surrounding contracts.
