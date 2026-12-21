# Round 47 — Native C ABI Foundation

Approved by the maintainer on 2026-12-21. Task 051, M05.
This record establishes approved scope; it is not implementation or
qualification evidence. The M05 plan must be recorded before implementation.

| ID | Area | Approved decision |
| --- | --- | --- |
| ABI-47-01 | Architecture | Optional C ABI separate from the C++ API and communication protocols; no new mandatory core mechanism. |
| ABI-47-02 | Public header | Introduce include/ue/abi/Extension.h, compatible with C11 and C++23, without STL types or C++ class layouts. |
| ABI-47-03 | Entry point | One canonical C symbol ue_extension_query with explicit linkage, export and calling-convention macros. |
| ABI-47-04 | Versioning | Independent major/minor ABI identity, initially 1.0; no universal pre-V1 binary stability promise. |
| ABI-47-05 | Representation | Documented native layout, fixed-width fields where relevant, typed pointers, natural alignment; no implicit serialization or arbitrary packing dependency. |
| ABI-47-06 | Evolution | Explicit structure sizes and caller-supplied output capacity; no access past the compatible prefix, no silent reinterpretation of future tables. |
| ABI-47-07 | Ownership | Initial descriptor written into caller-owned memory; no implicit allocation transfer or cross-runtime release. Future opaque references require separate lifetime contracts. |
| ABI-47-08 | Errors | Fixed-width status codes, zero success, documented stable values. Valid output remains unchanged on failure; explicit native error translation. |
| ABI-47-09 | Execution | Synchronous initial query; no retention of supplied pointers, asynchronous callback or implicit authority transfer. No C++ exception crosses the boundary. |
| ABI-47-10 | Security | Initial boundary for already approved trusted native code only; no untrusted native loading, confinement or arbitrary-pointer-validation claim. |
| ABI-47-11 | Interoperability | Initial Windows x64 and Linux x64 C/C++ qualification with MSVC/GCC/Clang as applicable; enable C compilation only in configurations requiring it, no mandatory C compiler for C++ core. |
| ABI-47-12 | Qualification | Layout, size, alignment, versions, status, insufficient capacity and unchanged-output negative cases; independently built producer/consumer, installed SDK, relevant cost measurements and complete applicable qualification. |

The first increment establishes only the initial binary boundary.
ABI negotiation beyond the initial compatible query belongs to Task 052;
trust/discovery, loading, activation, contribution publication, lifetime and
replacement remain separate tasks. Do not execute arbitrary native modules.
See [M05 plan](m05-task-plan.md) and [implementation architecture](../../docs/implementation-architecture.md#93-versioned-c-abi).
