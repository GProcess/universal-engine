# Typed Results and Native Contracts

## 1. Purpose

This document establishes the initial native result contract
implemented by Task 023.

It complements the fundamental error semantics and provides
a reusable mechanism for explicitly representing successful
and failed native operations.

## 2. Native Representation

Universal Engine provides the following alias:

```cpp
template <typename ValueType>
using TResult = std::expected<ValueType, std::error_code>;
```

The alias directly reuses the C++23 standard library.

It introduces no additional object representation, allocation,
runtime dispatch or proprietary result implementation.

The characteristics of the underlying standard library and
stored value remain applicable.

```mermaid
flowchart TD
    Operation["Native operation"]
    Result["ue::TResult<ValueType>"]
    Success["Successful result"]
    Failure["Failed result"]
    Value["Typed value or void"]
    Error["std::error_code"]

    Operation --> Result
    Result --> Success
    Result --> Failure
    Success --> Value
    Failure --> Error
```

## 3. Result Semantics

### 3.1. Successful Result

A successful result contains a value of the specified type.

```cpp
const ue::TResult<int> result = 42;
```

The result state remains distinct from the stored value.

For example, a successful boolean result may contain false.

```cpp
const ue::TResult<bool> result = false;
```

The result remains successful because it contains a value.

### 3.2. Successful Result Without a Value

Operations that do not return a value may use `TResult<void>`.

```cpp
const ue::TResult<void> result{};
```

This representation explicitly distinguishes successful
completion from failure.

### 3.3. Failed Result

A failed result contains an error code.

```cpp
const ue::TResult<int> result = std::unexpected(
    ue::make_error_code(ue::EErrorCode::InvalidState));
```

Engine-specific, standard, native and custom error domains
remain compatible with the result representation.

### 3.4. Error Validity

A failed result produced by an engine API using TResult
must contain a nonzero error code.

The native std::expected implementation does not enforce
this requirement.

A zero-valued error can therefore exist in the failure
alternative.

This possibility does not change the result state and must
not be interpreted as successful completion.

The nonzero error requirement is an API contract rather than
an invariant automatically enforced by the alias.

### 3.5. Default Construction

A default-constructed TResult represents success when
default construction is supported by its value type.

The stored value is value-initialized.

A default-constructed TResult<void> represents success
without a value.

Default construction must not be used to represent a pending,
uninitialized or indeterminate operation.

## 4. Result Access

Include `ue/foundation/Result.hpp`. TResult is an alias, not a wrapper:
the declarations, overloads, constraints and exception specifications
are those of std::expected<ValueType, std::error_code> in the selected
compatible C++23 standard library. There is no engine-specific member
API beyond that alias.

| Operation family | Usage boundary |
| --- | --- |
| has_value, explicit bool | Inspect the active alternative, not the truthiness of the stored value or numeric error. |
| operator*, operator-> | Observe the value with the successful-result precondition and the applicable non-void specialization. |
| value | Checked access; failure throws the standard bad_expected_access error. |
| error | Observe the error only with the failed-result precondition. |
| Construction, assignment, emplace, swap | Use the operations available for the actual specialization and obey standard-library constraints and ownership rules. |
| value_or, error_or and monadic operations | Use only the operations provided for the selected specialization and standard-library version; no new engine-specific guarantee or independent exhaustive qualification follows from the alias. |

References and pointers obtained from an alternative borrow its lifetime.
Changing the active alternative or destroying the result can invalidate
them. The alias supplies no synchronization around caller-owned state.

The result state can be inspected through has_value() or
the explicit boolean conversion.

Consumers must establish the correct result state before
accessing its active alternative.

Dereferencing a result requires a successful result.

Accessing its error requires a failed result.

The standard value() accessor performs checked access and
may throw std::bad_expected_access when no value is present.

Using TResult does not automatically establish a noexcept
contract for an operation.

## 5. Ownership and Lifetime

TResult preserves the ownership and lifetime semantics of its
stored value and error representation.

It supports compatible:

- Copyable values.
- Move-only values.
- Value-owned resources.
- Shared ownership.
- Non-owning representations.
- Values with nontrivial destruction.

Copying and moving a result follows the corresponding standard
library semantics.

Moving a successful result does not necessarily change its
success state. The stored value may become moved-from.

Replacing an active value with an error destroys the previous
value according to its applicable lifetime semantics.

Destroying a result destroys its active alternative.

An error category must remain valid throughout every use of
an associated error code stored in a result.

TResult does not extend the lifetime of externally referenced
resources or error categories automatically.

## 6. Native Contracts

Native contracts should use existing language mechanisms
whenever they express the required guarantees sufficiently.

| Responsibility | Representative mechanism |
| --- | --- |
| Parameter types | C++ types |
| Result types | C++ return types |
| Generic constraints | C++ concepts |
| Expected failures | TResult where appropriate |
| Ownership | RAII |
| Borrowing | References, pointers and suitable views |
| Exception guarantees | noexcept where justified |
| Important return values | nodiscard where appropriate |
| Preconditions | Documented requirements and applicable validation |
| Postconditions | Documented guarantees and observable behavior |

TResult is not mandatory for operations that do not require
explicit failure representation.

Specialized result representations remain permitted when
different or additional semantics are necessary.

## 7. Representative Native Contract

The result tests include a representative unsigned integer
division operation.

Its contract accepts two unsigned integer values and returns
either a calculated value or an explicit invalid argument
error.

```mermaid
flowchart TD
    Input["Unsigned integer operands"]
    Validate{"Divisor equals zero?"}
    Failure["Failed result: invalid argument"]
    Calculate["Calculate integer quotient"]
    Success["Successful typed result"]

    Input --> Validate
    Validate -->|Yes| Failure
    Validate -->|No| Calculate
    Calculate --> Success
```

The operation demonstrates native parameter typing, input
validation, explicit outcomes and an applicable noexcept
guarantee.

It is a test implementation rather than a public mathematical
function provided by the core.

## 8. Interoperability and Limitations

TResult is a native C++ representation.

Its binary layout must not be assumed compatible across
independent compilers, standard library implementations,
architectures or runtime configurations.

It must not be transferred directly through an independent
C ABI or communication protocol without an appropriate
representation contract.

Additional outcomes, including partial completion and
indeterminate effects, may require specialized representations.

The initial result mechanism does not replace the complete
execution and outcome semantics established by the operational
architecture.

## 9. Resource Characteristics

The alias introduces no additional storage or runtime behavior
beyond its underlying standard library type.

The stored value, error representation and applicable standard
library operations determine actual resource consumption.

The following object sizes were measured during local
Task 023 validation.

All values are expressed in bytes.

| Specialization | MSVC Debug | MSVC Release | GCC Debug | GCC Release | Clang Debug | Clang Release |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| TResult<void> | 24 | 24 | 24 | 24 | 24 | 24 |
| TResult<bool> | 24 | 24 | 24 | 24 | 24 | 24 |
| TResult<uint32_t> | 24 | 24 | 24 | 24 | 24 | 24 |
| TResult<uint64_t> | 24 | 24 | 24 | 24 | 24 | 24 |
| TResult<SVersion> | 24 | 24 | 24 | 24 | 24 | 24 |
| TResult<unique_ptr<int>> | 24 | 24 | 24 | 24 | 24 | 24 |
| TResult<string> | 48 | 40 | 40 | 40 | 40 | 40 |

All 42 measured specialization and configuration combinations
reported an alignment of 8 bytes.

The associated std::error_code representation remained
16 bytes with an alignment of 8 bytes.

These measurements describe the tested environments rather
than portable object layout guarantees.

They exclude separately allocated resources and other
environment-specific overhead.

Allocation frequency and execution latency have not been
independently benchmarked.

## 10. Toolchain Compatibility

The result mechanism requires a C++23 standard library
providing std::expected.

All six local configurations reported the following
feature-test macro value:

```cpp
__cpp_lib_expected == 202211L
```

This value indicates advertised support for std::expected
and its monadic operations.

Individual monadic operations are not qualified by the
initial result tests.

During Task 023, the CI Clang compiler was upgraded from version 18
to version 19 to address compatibility with std::expected and
libstdc++. The eight named jobs, Ubuntu 24.04 environment, GCC 14
configuration and reference formatter described that historical change.
For current SDK requirements, see [SDK distribution](sdk-distribution.md).
The result alias itself introduces no additional third-party runtime
dependency. Actual compatibility remains dependent on the selected
compiler and standard library, and requires applicable qualification.

## 11. Validation

The initial result test executable provides the following
runtime checks.

| Test group | Checks |
| --- | ---: |
| Successful results | 6 |
| Failed results | 6 |
| Void results | 4 |
| Move-only results | 4 |
| Value lifetime | 6 |
| Zero error semantics | 2 |
| Native contract | 4 |
| Total | 32 |

Four compile-time assertions verify type identity and
representative copy and move properties.

Seven result specializations are measured in each local
configuration.

Local validation succeeded using MSVC, GCC and Clang
in Debug and Release configurations.

The existing version and error tests also remained successful.

The complete local CTest inventory produced 18 successful
test executions across six configurations.

This validation does not establish complete support for
every possible value type or every standard library
implementation.

## 12. Technical Decisions

| ID | Decision |
| --- | --- |
| NR-20-01 | Reuse std::expected without introducing a proprietary result implementation. |
| NR-20-02 | Provide the ue::TResult<ValueType> alias for results using std::error_code. |
| NR-20-03 | Distinguish successful results containing a value, successful results without a value and failed results. |
| NR-20-04 | Require nonzero error codes for failed results produced by engine APIs using TResult. |
| NR-20-05 | Use TResult proportionally without imposing it on operations that do not require explicit failure representation. |
| NR-20-06 | Prefer native C++ types, concepts and guarantees before introducing additional contract abstractions. |
| NR-20-07 | Permit specialized result representations when additional or different semantics are required. |
| NR-20-08 | Upgrade the CI Clang compiler from version 18 to version 19 without redefining compiler feature macros or introducing compatibility workarounds. |
| NR-20-09 | Validate result semantics, errors, move-only values, lifetime and memory characteristics across the supported local configurations and applicable CI jobs. |

## 13. References

- [Foundation Decisions](foundation-decisions.md)
- [Coding Standards](coding-standards.md)
- [Fundamental Model](fundamental-model.md)
- [Operational Architecture](operational-architecture.md)
- [Implementation Architecture](implementation-architecture.md)
- [Implementation Roadmap](roadmap.md)
- [Fundamental Error Semantics](error-semantics.md)
