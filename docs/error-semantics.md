# Fundamental Error Semantics

## 1. Purpose

This document describes the initial native error mechanism
provided by Universal Engine.

It establishes the contract implemented by Task 022 and
complements the fundamental and operational architecture.

## 2. Native Representation

Universal Engine uses `std::error_code` as its initial native
error representation.

The mechanism supports:

- Engine-specific errors.
- Standard portable error conditions.
- Native system errors.
- Custom error categories.

No proprietary error wrapper or global error registry is
required.

```mermaid
flowchart TD
    Engine["Universal Engine error codes"]
    Generic["Standard generic errors"]
    System["Native system errors"]
    Custom["Custom error categories"]

    Engine --> Code["std::error_code"]
    Generic --> Code
    System --> Code
    Custom --> Code

    Code --> Identity["Category and numeric value"]
    Code --> Diagnostic["Diagnostic message on demand"]
```

## 3. Engine Error Domain

The initial engine error enumeration is `ue::EErrorCode`.

The category name is `universal_engine`.

| Enumerator | Value | Meaning |
| --- | ---: | --- |
| `None` | 0 | Absence of an error |
| `InvalidState` | 1 | The current state does not permit the requested behavior |
| `AlreadyExists` | 2 | An element with the requested exact key already exists in the selected scope |
| `NotFound` | 3 | No element with the requested exact key exists in the selected scope |
| `Ambiguous` | 4 | More than one element satisfies the applicable selection criteria |

Additional codes must be introduced according to actual
semantic requirements.

Existing standard error conditions should be reused when
their semantics are sufficient.

The numeric values of existing codes must not be reassigned
to different meanings.

## 4. Native Usage

Include `ue/foundation/Error.hpp`. The public EErrorCode is a scoped
enumeration with underlying type int and the values in the table above.

| Declaration | Contract |
| --- | --- |
| `ue::make_error_code(ue::EErrorCode) noexcept` | Returns std::error_code by value using the supplied numeric value and the core-owned category. The function is nodiscard. |
| `std::is_error_code_enum<ue::EErrorCode>` | Specializes std::true_type so standard error-code construction can use the engine's customization. |

Construction does not validate membership in the named enumeration.
An explicitly converted, representable unknown enum value retains its
numeric value and category, with the documented fallback diagnostic.
The category is not a public independent object or factory. Its
standard error-condition behavior is not a project-specific mapping
to std::errc values. Do not equate errors by diagnostic text or number.

```cpp
#include <ue/foundation/Error.hpp>

const std::error_code error = ue::EErrorCode::InvalidState;
```

Explicit construction is also supported through
`ue::make_error_code`.

The function name follows the standard C++ error code
customization convention.

Standard and custom error categories remain directly usable
without modifying the engine.

## 5. Error Identity

Native error identity depends on both the category and its
numeric value.

Identical numeric values from distinct categories do not
necessarily identify the same error.

A category name alone is not sufficient to establish globally
unique error identity.

A zero-valued error code evaluates to false in a boolean
context.

Zero-valued codes from distinct categories are not necessarily
equal.

Error conditions and category-specific error codes must remain
semantically distinct.

## 6. Diagnostics

Diagnostic messages are generated on demand through
`std::error_code::message()`.

The native representation does not require an embedded
diagnostic string, stack trace or arbitrary context object.

Unknown engine error values produce a fallback diagnostic.

Diagnostic messages are intended for human interpretation.
They must not be treated as stable machine-readable identifiers.

Message generation may allocate memory and may throw.

Additional diagnostic information may be introduced separately
when justified by actual requirements.

## 7. Category Lifetime

An error code references its associated error category.

The category must remain valid throughout every use of
the corresponding error code.

The engine category has static storage duration and is
shared within the corresponding linked core implementation.

Error codes must not be used after their associated category
has been destroyed.

Custom categories must satisfy the same lifetime requirements.

Independent copies of a statically linked implementation must
not be assumed to provide identical category instances.

Dynamic integration mechanisms must preserve category
and implementation lifetimes or explicitly convert errors
before releasing the originating implementation.

## 8. Interoperability

The native representation is not a universal binary or
serialized error format.

The following properties must not be assumed portable:

- Object size.
- Object alignment.
- Internal memory layout.
- Category addresses.
- Category identity across independent binaries.

Each binary or communication contract defines its own representation.
For example, the [extension query ABI](native-c-abi.md) returns a
fixed-width `ue_abi_status`. [Boundary framing](boundary-representation.md)
defines how to carry a payload. It does not specify a portable encoding
of `std::error_code`.

Native error information should be preserved whenever its
semantics can be represented safely.

## 9. Resource Characteristics

The initial implementation introduces:

- No proprietary error wrapper.
- No global error registry.
- No external dependency.
- No explicit dynamic allocation during engine error code
  construction.
- No mandatory diagnostic message construction.

The following native object measurements were obtained
during Task 022 validation.

| Environment | Configuration | Size | Alignment |
| --- | --- | ---: | ---: |
| Windows MSVC | Debug | 16 bytes | 8 bytes |
| Windows MSVC | Release | 16 bytes | 8 bytes |
| Linux GCC | Debug | 16 bytes | 8 bytes |
| Linux GCC | Release | 16 bytes | 8 bytes |
| Linux Clang | Debug | 16 bytes | 8 bytes |
| Linux Clang | Release | 16 bytes | 8 bytes |

These measurements describe the tested environments rather
than portable representation guarantees.

Allocation behavior, execution latency and diagnostic
generation costs require separate quantitative measurements
when relevant.

## 10. Validation

The initial error test executable verifies:

| Test group | Checks |
| --- | ---: |
| Engine errors | 11 |
| Standard errors | 4 |
| Custom error domain | 3 |
| Total | 18 |

Local validation succeeded across all six Debug and Release
configurations using MSVC, GCC and Clang.

The existing version test also remained successful.

The local CTest inventory therefore produced 12 successful
test executions across six configurations.

Dynamic library unloading, cross-process error conversion and
rich diagnostics remain outside the scope of this increment.

## 11. Technical Decisions

| ID | Decision |
| --- | --- |
| ES-19-01 | Reuse `std::error_code` as the initial native error representation. |
| ES-19-02 | Support open and extensible error domains. |
| ES-19-03 | Reuse suitable standard errors and introduce engine-specific codes according to actual requirements. |
| ES-19-04 | Keep additional diagnostics optional and generate messages on demand. |
| ES-19-05 | Use explicit compatible conversions and specialized representations at interoperability boundaries. |
| ES-19-06 | Use explicit results for expected failures and translate exceptions at applicable boundaries. |
| ES-19-07 | Preserve the validity of categories and associated references throughout their use. |
| ES-19-08 | Use the existing core library without introducing additional external dependencies. |

## 12. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
