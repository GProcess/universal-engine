# Coding Standards

## 1. Purpose

This document defines the canonical coding standards of Universal Engine.

Its purpose is to ensure consistency, readability, correctness, security,
portability, maintainability and resource efficiency throughout the project.

These standards apply to project-owned code. Third-party and generated code
may retain their original conventions when required.

All standards must remain consistent with the approved foundation decisions.

## 2. Governing Principles

- Prefer simplicity over unnecessary complexity.
- Prefer correctness and safety over speculative optimization.
- Prefer explicit semantics over implicit assumptions.
- Prefer meaningful abstractions over mechanical abstraction.
- Prefer reusable mechanisms over duplicated implementations.
- Introduce dependencies only when justified.
- Introduce functionality incrementally.
- Measure performance before introducing significant optimizations.
- Preserve interoperability.
- Avoid artificial architectural limitations.
- Maintain comprehensive, accurate and accessible documentation.

## 3. Language

C++23 is the primary implementation language.

Modern language and standard library features should be used whenever
they improve correctness, clarity, safety, expressiveness or efficiency.

No programming paradigm is universally preferred.

Procedural, object-oriented, functional, generic, data-oriented and
low-level programming may be used according to actual requirements.

Compiler-specific language extensions must not be required by the
portable core.

Project-owned code, identifiers, comments, technical messages and
documentation must be written in English.

## 4. Naming Conventions

### 4.1. General Rules

Names must communicate purpose and semantics.

Avoid unnecessary abbreviations, ambiguous names, redundant information
and names that expose incidental implementation details.

Project-defined source identifiers must use ASCII characters.

The primary C++ namespace is `ue`.

Naming conventions must not prevent compatibility with external systems,
language requirements, standard library facilities or established contracts.

### 4.2. Type Names

| Entity | Convention | Example |
| --- | --- | --- |
| Ordinary class | PascalCase | `Engine` |
| Data structure | S + PascalCase | `SVersion` |
| Enumeration | E + PascalCase | `EErrorCode` |
| Abstract interface | I + PascalCase | `ITransport` |
| Class template | T + PascalCase | `TResult` |
| Structure template | T + PascalCase | `TBuffer` |
| Interface template | I + PascalCase | `IProvider` |
| Alias template | T + PascalCase | `TResult` |
| C++ concept | C + PascalCase | `CSerializable` |
| Union | PascalCase | `Storage` |
| Ordinary type alias | PascalCase | `ResourceId` |
| Nested type | Corresponding type convention | `Engine::SConfiguration` |
| Template specialization | Original template name | `TResult<void>` |

### 4.3. Type Prefixes

Universal Engine uses selective semantic type prefixes.

| Prefix | Meaning | Example |
| --- | --- | --- |
| C | C++ concept | `CSerializable` |
| E | Enumeration | `EErrorCode` |
| I | Abstract interface | `ITransport` |
| T | Type or alias template | `TBuffer` |
| S | Data structure | `SVersion` |
| None | Ordinary class, union or alias | `Engine` |

Prefixes must not be combined.

When multiple categories apply, the following precedence is used:

    C > E > I > T > S > No prefix

Examples:

- A structure template is named `TBuffer`, not `TSBuffer`.
- An abstract interface template is named `IProvider`, not `TIProvider`.
- An abstract interface declared using `struct` retains the `I` prefix.
- A concrete alias of a template specialization does not inherit the
  template prefix automatically.
- A function template follows function naming conventions.

Type prefixes describe semantic roles rather than incidental implementation
details.

Changes to implementation details must not automatically require public
type names to change.

### 4.4. Classes and Structures

Use `class` primarily for types that encapsulate behavior, ownership,
resources or invariants.

Use `struct` primarily for data-oriented types whose public representation
is part of their intended contract.

Structures may contain constructors, member functions and other appropriate
language features.

The distinction is semantic rather than a restriction on C++ capabilities.

### 4.5. Functions and Methods

| Entity | Convention | Example |
| --- | --- | --- |
| Free function | PascalCase | `CreateEngine()` |
| Public method | PascalCase | `Start()` |
| Protected method | PascalCase | `Initialize()` |
| Private method | PascalCase | `ValidateState()` |
| Static function | PascalCase | `Create()` |
| Virtual function | PascalCase | `Execute()` |
| Function template | PascalCase | `Convert<ValueType>()` |
| Coroutine function | PascalCase | `ReadAsync()` |
| Event handler | Handle + event name | `HandleConnectionClosed()` |

Constructors, destructors, operators, conversion functions and other
language-defined declarations follow the syntax required by C++.

The `Async` suffix may be used to distinguish asynchronous operations
when this distinction is meaningful.

Do not apply the `T` prefix to function templates.

### 4.6. Variables, Members and Constants

| Entity | Convention | Example |
| --- | --- | --- |
| Local variable | camelCase | `resourceCount` |
| Function parameter | camelCase | `resourceId` |
| Ordinary local const variable | camelCase | `resourceCount` |
| Local constexpr constant | PascalCase | `BufferCapacity` |
| Mutable namespace variable | camelCase | `activeInstances` |
| Named namespace constant | PascalCase | `DefaultTimeout` |
| Static local variable | Corresponding local convention | `instanceCount` |
| Public data member | PascalCase | `ResourceCount` |
| Protected data member | PascalCase + underscore | `ResourceCount_` |
| Private data member | PascalCase + underscore | `ResourceCount_` |
| Public static member | PascalCase | `InstanceCount` |
| Protected static member | PascalCase + underscore | `InstanceCount_` |
| Private static member | PascalCase + underscore | `InstanceCount_` |
| Public member constant | PascalCase | `DefaultCapacity` |
| Protected member constant | PascalCase + underscore | `DefaultCapacity_` |
| Private member constant | PascalCase + underscore | `DefaultCapacity_` |
| Thread-local variable | Corresponding scope convention | `currentContext` |
| Variable template | PascalCase | `DefaultValue` |
| Enumerator | PascalCase | `NotFound` |

Member visibility takes precedence over constness, constant expression
semantics and static storage duration.

Ordinary local variables qualified with `const` retain camelCase.

Local constants declared using `constexpr` use PascalCase.

Do not introduce a naming prefix solely because a variable is static,
global, thread-local, constant or mutable.

### 4.7. Template Parameters

| Entity | Convention | Example |
| --- | --- | --- |
| Type parameter | PascalCase | `ValueType` |
| Constant template parameter | PascalCase | `Capacity` |
| Template template parameter | PascalCase | `ContainerType` |
| Parameter pack | PascalCase | `ArgumentTypes` |

Use plural names for parameter packs when appropriate.

### 4.8. Modern Declarations

| Entity | Convention | Example |
| --- | --- | --- |
| Local lambda variable | camelCase | `validateResource` |
| Lambda init-capture | camelCase | `resourceId` |
| Lambda parameter | camelCase | `value` |
| Local structured binding | camelCase | `resourceId` |
| Loop variable | camelCase | `resource` |
| Exception parameter | camelCase | `error` |
| Label | snake_case | `cleanup` |
| Namespace alias | snake_case | `fs` |

Callbacks and callable objects follow the naming convention appropriate
to their declaration, scope and visibility.

### 4.9. Namespaces and Macros

Namespaces and namespace aliases use snake_case.

Examples:

- `ue`
- `ue::detail`
- `ue::platform`
- `ue::resource_management`

Project-defined macros use the `UE_` prefix followed by uppercase
snake_case.

Examples:

- `UE_EXPORT`
- `UE_ABI_VERSION`
- `UE_PLATFORM_WINDOWS`

Macros must only be introduced when justified.

### 4.10. Boolean Names

Boolean names should express a meaningful condition or predicate.

| Meaning | Variable | Function |
| --- | --- | --- |
| State | `isRunning` | `IsRunning()` |
| Possession | `hasResource` | `HasResource()` |
| Authorization | `canExecute` | `CanExecute()` |
| Requirement | `requiresIsolation` | `RequiresIsolation()` |
| Intention | `shouldRestart` | `ShouldRestart()` |
| Compatibility | `isCompatible` | `IsCompatible()` |
| Activation | `isEnabled` | `IsEnabled()` |
| Success | `hasSucceeded` | `HasSucceeded()` |

Prefer positive conditions when they improve readability.

Boolean variables do not require a dedicated type prefix.

### 4.11. Representation Independence

Names must not unnecessarily encode memory representation, storage
duration or implementation details.

The following prefixes are not used systematically:

- `p` for pointers.
- `ptr` for pointers.
- `ref` for references.
- `b` for booleans.
- `m` for members.
- `g` for global variables.
- `s` for static variables.

Semantic distinctions may be expressed when relevant.

Examples:

| Meaning | Example |
| --- | --- |
| Resource | `resource` |
| Collection | `resources` |
| Iterator | `resourceIterator` |
| Handle | `resourceHandle` |
| View | `resourceView` |
| Index | `resourceIndex` |
| Element count | `resourceCount` |

A change in memory representation should not automatically require
an identifier to change.

### 4.12. Acronyms and Numbers

Acronyms follow the casing rules of the surrounding identifier.

| Concept | PascalCase | camelCase |
| --- | --- | --- |
| HTTP | `HttpClient` | `httpClient` |
| API | `ApiVersion` | `apiVersion` |
| ABI | `AbiVersion` | `abiVersion` |
| IPC | `IpcTransport` | `ipcTransport` |
| UUID | `UuidGenerator` | `uuidGenerator` |
| CPU | `CpuInfo` | `cpuInfo` |
| GPU | `GpuDevice` | `gpuDevice` |
| IPv6 | `Ipv6Address` | `ipv6Address` |
| UTF-8 | `Utf8String` | `utf8String` |
| SHA-256 | `Sha256Digest` | `sha256Digest` |
| 3D | `Vector3d` | `vector3d` |
| XML | `XmlDocument` | `xmlDocument` |
| JSON | `JsonValue` | `jsonValue` |

Numbers follow the terms to which they belong.

Conventional spellings remain appropriate in external interfaces
that require them.

### 4.13. Units

Units should be represented by the type whenever practical.

Include units in identifiers when the type alone does not communicate
the unit.

Examples:

```cpp
std::uint64_t sizeBytes;
std::uint32_t timeoutMs;

std::chrono::milliseconds timeout;
```

Avoid ambiguous numerical quantities.

### 4.14. Semantic Operation Names

Use consistent verbs to communicate intended operation semantics.

| Verb | Intended meaning |
| --- | --- |
| Get | Retrieve information or an element |
| Set | Modify a value or state |
| Find | Search for a potentially absent element |
| Try | Attempt an operation with an anticipated failure possibility |
| Create | Create a new entity |
| Destroy | End the existence of an entity |
| Acquire | Acquire access or a resource |
| Release | Release access or a resource |
| Register | Register a contribution or entity |
| Unregister | Remove a registration |
| Resolve | Determine an applicable reference or implementation |
| Load | Load an element |
| Unload | Unload an element |
| Open | Open access |
| Close | Close access |
| Start | Start an activity |
| Stop | Stop an activity |
| Request | Request an action |
| Execute | Perform an operation |
| Invoke | Invoke an operation or callable |
| Validate | Verify compliance with requirements |
| Parse | Interpret a representation |
| Serialize | Produce a serialized representation |
| Deserialize | Reconstruct a serialized representation |
| To | Convert to a representation |
| From | Construct from a representation |
| On | Represent an event or notification hook |
| Handle | Process an event |

This vocabulary is extensible.

Names communicate intent but do not replace formal contracts.

Success conditions, ownership, failure behavior, side effects, blocking
behavior and other guarantees must be defined by the applicable contract.

### 4.15. Reserved Identifiers

Project-defined identifiers must not use names reserved by the applicable
language, standard library, platform or external contract.

In particular, avoid:

- Identifiers containing a double underscore in C++.
- Identifiers beginning with an underscore followed by an uppercase letter.
- Identifiers beginning with an underscore in the global namespace.

Public C identifiers must not use names reserved by the C standard or
supported platforms.

Avoid the `_t` suffix for project-defined public C types to preserve
compatibility with POSIX naming reservations.

### 4.16. Interoperability and Exceptions

Preserve identifiers required by language features, standard library
contracts, external APIs, protocols and code generators.

Examples:

- `main`
- `operator==`
- `operator<=>`
- `begin`
- `end`
- `size`
- `await_ready`
- `await_suspend`
- `await_resume`
- `CreateFileW`
- `pthread_create`

Third-party code may retain its original naming conventions.

Naming standards must never obstruct required interoperability.

Runtime identifiers for capabilities, resources, contracts, protocols
and extensions are governed by their respective runtime contracts,
not by source-code naming conventions.

## 5. C and C ABI Naming

C source code and C binary interfaces use a distinct naming convention.

| Entity | Convention | Example |
| --- | --- | --- |
| Public C function | ue_snake_case | `ue_create_engine` |
| Public C type | ue_snake_case | `ue_engine` |
| Public structure | ue_snake_case | `ue_version` |
| Public opaque handle | ue_snake_case | `ue_engine_handle` |
| Public enumeration type | ue_snake_case | `ue_error_code` |
| Public enumerator | UE_UPPER_SNAKE_CASE | `UE_ERROR_NOT_FOUND` |
| Public callback type | ue_snake_case | `ue_completion_callback` |
| Public macro | UE_UPPER_SNAKE_CASE | `UE_ABI_VERSION` |
| Structure member | snake_case | `resource_count` |
| Function parameter | snake_case | `resource_id` |
| Local variable | snake_case | `resource_count` |
| Internal function | snake_case | `validate_context` |
| Internal type | snake_case | `resource_entry` |

Project-owned externally linked C symbols must be appropriately prefixed
to avoid collisions.

Public C type names, function names and other identifiers must account
for the identifier namespaces defined by the C language.

Detailed binary compatibility, representation, allocation, calling
convention and versioning requirements are defined by the applicable
ABI contracts.

## 6. Files and Directories

### 6.1. Naming

| Entity | Convention | Example |
| --- | --- | --- |
| C++ header | PascalCase | `Engine.hpp` |
| C++ source | PascalCase | `Engine.cpp` |
| Dedicated structure file | Full type name | `SVersion.hpp` |
| Dedicated enumeration file | Full type name | `EErrorCode.hpp` |
| Dedicated interface file | Full type name | `ITransport.hpp` |
| Dedicated template file | Full type name | `TResult.hpp` |
| Grouped C++ file | Responsibility name | `Types.hpp` |
| C header | snake_case | `engine.h` |
| Public dual-language C ABI header in `ue/abi/` | PascalCase | `Extension.h` |
| C source | snake_case | `engine.c` |
| C++ test file | PascalCase + Tests | `EngineTests.cpp` |
| C++ benchmark file | PascalCase + Benchmarks | `EngineBenchmarks.cpp` |
| Directory | snake_case | `resource_management` |
| Documentation | kebab-case | `coding-standards.md` |
| Configuration | Tool or format convention | `settings.toml` |

Established repository file names, including `README.md`, `LICENSE`,
`CMakeLists.txt` and `CMakePresets.json`, retain their conventional names.
The four existing public C11/C++23 ABI headers (Activation.h,
Contribution.h, Extension.h and Lifetime.h) retain their published
PascalCase include paths. C-only files retain the snake_case convention;
C identifier conventions are unchanged.

### 6.2. Organization

Public C++ headers are located under `include/ue/`.

Private implementation files are located under `src/`.

Tests are located under `tests/`.

Documentation is located under `docs/`.

Additional directories must be introduced only when justified by actual
project responsibilities.

Dedicated files use the complete name of their primary type.

Grouped files use a name describing their common responsibility.

Do not require one file per class when grouping related declarations
provides a clearer organization.

Avoid empty directories and speculative source files.

### 6.3. Filesystem Portability

Do not create file or directory names that differ only by letter case.

File references and include directives must use the exact corresponding
filename casing.

Platform-specific implementations may be identified through descriptive
file names or dedicated directories.

Avoid filenames incompatible with supported filesystems.

## 7. Formatting

### 7.1. General Rules

C and C++ source formatting is governed by `.clang-format`.

General editing conventions are governed by `.editorconfig`.

Repository text normalization is governed by `.gitattributes`.

| Property | Convention |
| --- | --- |
| Indentation | Four spaces |
| Indentation tabs | Not permitted |
| Continuation indentation | Four spaces |
| Target line length | 100 characters |
| Brace style | Allman |
| Namespace indentation | Enabled |
| Pointer alignment | `Type* pointer` |
| Reference alignment | `Type& reference` |
| Source encoding | UTF-8 without BOM |
| Text line endings | LF |
| Windows batch line endings | CRLF |
| Final newline | Required |
| Trailing whitespace | Avoided |

Format-specific exceptions are permitted when required by the applicable
file format or tool.

### 7.2. Braces and Control Flow

Control statement bodies must use braces, including single-statement
bodies.

Use Allman brace placement for function definitions, class definitions,
structure definitions, namespaces, enumerations and control statements.

Initializer lists and other brace-based language constructs follow
the applicable formatter rules.

Line length is a readability target rather than a reason to damage
meaningful code or unavoidable literals.

### 7.3. Example

```cpp
#pragma once

#include <cstddef>
#include <cstdint>

namespace ue
{
    enum class EEngineState
    {
        Stopped,
        Running,
        Failed
    };

    struct SVersion
    {
        std::uint32_t Major;
        std::uint32_t Minor;
        std::uint32_t Patch;
    };

    class Engine
    {
    public:
        static constexpr std::size_t DefaultCapacity = 64;

        [[nodiscard]] bool IsRunning() const noexcept
        {
            return State_ == EEngineState::Running;
        }

    private:
        EEngineState State_ = EEngineState::Stopped;
    };
} // namespace ue
```

This example illustrates naming and formatting conventions only.

It does not define actual engine types, operations or contracts.

### 7.4. Formatter Compatibility

The project uses a common clang-format configuration.

The initial reference formatter version is clang-format 19.1.7.

Other formatter versions may be used when their output remains compatible
with the reference formatter.

Configuration compatibility alone does not guarantee identical formatting
output across formatter versions.

Changes to the reference formatter version must be deliberate and
documented.

Formatting validation does not replace code review or semantic validation.

## 8. Headers and Dependencies

Project-owned C and C++ headers use `#pragma once`.

If a supported toolchain requires an alternative header protection
mechanism, the exception must be documented.

Public headers must be self-contained.

Headers must explicitly include the dependencies they require.

Avoid relying on accidental transitive includes.

Forward declarations may be used when they reduce unnecessary
dependencies without reducing clarity or correctness.

Avoid unnecessary dependencies between public interfaces and private
implementation details.

Internal declarations may use the `ue::detail` namespace when appropriate.

The `detail` namespace does not constitute a stable public API unless
explicitly documented otherwise. Required implementation headers may
be installed without becoming supported standalone public interfaces.
Public aliases of detail types retain their documented supported usage;
this does not freeze the underlying detail names. See
[SDK Integration](sdk-integration.md#v1-public-source-contract).

## 9. C++ Language Practices

### 9.1. Types and Variables

Prefer strong typing and explicit semantics.

Use `auto` when the deduced type is clear or repeating it adds no
meaningful information.

Use `const` when mutation is not required.

Use `constexpr` when compile-time evaluation or constant expression
semantics are appropriate.

Initialize objects before use.

Conversions must preserve the intended semantics and must be explicit
when they could otherwise be ambiguous or unsafe.

### 9.2. Functions

Functions should have coherent responsibilities and explicit contracts.

Use `[[nodiscard]]` for results whose accidental omission could cause
incorrect behavior.

Use `noexcept` only when the corresponding exception guarantee is valid.

Do not impose a universal maximum function size.

Prefer clear control flow and avoid unnecessary complexity.

### 9.3. Generic Programming

Templates and concepts may be used when they improve reuse, correctness,
performance or expressiveness.

Do not introduce templates solely for hypothetical future requirements.

Template constraints should express the requirements actually needed
by the implementation.

### 9.4. Object-Oriented Programming

Use encapsulation to preserve invariants and ownership semantics.

Prefer composition over inheritance when composition better expresses
the intended relationship.

Use inheritance and dynamic polymorphism when justified by the contract.

Abstract interfaces should define coherent responsibilities.

Do not introduce interface classes solely to wrap every concrete type.

### 9.5. Standard Library Facilities

Prefer appropriate standard library facilities over unnecessary
custom implementations.

Examples include:

- `std::optional` for appropriate optional values.
- `std::variant` for alternatives between known types.
- `std::expected` for appropriate value-or-error outcomes.
- `std::span` for appropriate non-owning contiguous views.
- `std::string_view` for appropriate non-owning string views.
- `std::chrono` for appropriate temporal quantities.
- Standard containers and algorithms according to actual requirements.

These are design preferences rather than mandatory representations for
every public or internal contract.

### 9.6. Unions and Alternative Types

Prefer `std::variant` over manually managed unions when representing
a value that may contain one of several known types.

Account for the applicable alternative lifetime, access, exception
and invalid-state semantics.

Raw unions may be used when justified by requirements such as:

- C interoperability.
- Native binary interfaces.
- Hardware representations.
- Explicit memory layout.
- Measured low-level performance requirements.

Union implementations must correctly manage active member lifetimes
and comply with applicable language rules.

Standard library object representations must not be assumed to provide
stable or portable binary layouts.

### 9.7. Undefined Behavior

Do not rely on undefined behavior.

Do not rely on undocumented compiler behavior or incidental object
representations.

Implementation-defined behavior must be handled explicitly whenever
it affects portability, correctness or public contracts.

## 10. Memory and Resource Management

Resource management must follow RAII wherever applicable.

Ownership, borrowing, sharing and lifetime must be explicit.

Prefer value semantics when they correctly represent the intended behavior.

Use `std::unique_ptr` for appropriate exclusive dynamic ownership.

Use `std::shared_ptr` only when shared ownership is required.

Raw pointers, references and views may represent non-owning access when
their lifetime requirements are satisfied.

Dynamic allocation must not be introduced unnecessarily.

Manual allocation and deallocation should be restricted to implementations
that genuinely require them.

Avoid unnecessary data copies and representation conversions.

Resource cleanup must remain correct during normal execution and failure.

Resource lifetime guarantees must remain valid across relevant
implementation, thread, process and extension boundaries.

## 11. Error Handling

Expected operational failures must use explicit, typed outcomes.

Error representations must preserve meaningful diagnostic information,
including native error information where applicable.

Exceptions must be contained or translated at the appropriate boundaries.

C++ exceptions must not propagate through C ABI boundaries.

Error handling must preserve resource ownership and lifetime guarantees.

Do not silently discard significant failures.

Assertions must not replace required validation of external or untrusted
input.

Detailed error and outcome contracts are defined separately.

## 12. Security

Security requirements apply to all relevant code.

Validate data at trust boundaries.

Apply the principle of least privilege.

Authorization must precede protected effects.

Do not treat untrusted input as valid merely because it was accepted by
a transport or deserializer.

Avoid undefined behavior, unsafe lifetime assumptions and unchecked
resource consumption.

Native extensions executing within the engine process must be explicitly
trusted.

Untrusted extensions must use effective isolation.

Security-sensitive behavior and limitations must be documented and tested.

## 13. Concurrency

Do not introduce concurrency without a justified requirement.

Shared mutable state must have explicit synchronization semantics.

Avoid data races, unnecessary synchronization and uncontrolled task
creation.

Cancellation, deadlines and shutdown behavior must preserve the
applicable contracts.

Do not create permanent background activities without a demonstrated need.

Document thread-safety guarantees where relevant.

## 14. Portability

The portable core must avoid unnecessary platform-specific dependencies.

Platform-specific implementations must remain behind appropriate
contracts.

Do not assume that native handles, binary layouts, integer sizes,
filesystem behavior or operating system semantics are universally
interchangeable.

Platform-specific capabilities must document their requirements and
limitations.

Preserve compatibility with the supported compilers and platforms.

## 15. Public Interfaces and ABI

Public interfaces must have explicit contracts.

C++ interfaces may use appropriate native language facilities.

Binary integration boundaries must use independently versioned C ABI
contracts where applicable.

C ABI contracts must not require compatibility between independently
compiled C++ standard library implementations.

Ownership, lifetime, allocation, error and versioning semantics must
be explicit at binary boundaries.

Detailed ABI conventions are defined when the corresponding interfaces
are introduced.

## 16. Performance and Resource Efficiency

Prefer efficient implementations that remain simple and correct.

Avoid unnecessary:

- Allocations.
- Copies.
- Representation conversions.
- Synchronization.
- Background activity.
- Indirection.
- External dependencies.
- Resource retention.

Optimization must be justified by actual requirements or reproducible
measurements.

Do not introduce unsafe behavior merely to obtain a potential performance
improvement.

## 17. Documentation

Documentation must be comprehensive, accurate, visual and maintained
alongside the implementation.

Document relevant:

- Public contracts.
- Ownership and lifetime guarantees.
- Preconditions and postconditions.
- Failure conditions.
- Thread-safety guarantees.
- Security requirements.
- Compatibility requirements.
- Platform restrictions.
- Architectural decisions.
- Significant performance characteristics.

Comments should explain reasons, constraints and guarantees.

Avoid comments that merely repeat obvious code.

Use diagrams where they materially improve understanding.

Documentation must support independent continuation by humans and
artificial intelligence assistants.

Maintain canonical documentation without unnecessary duplication.

## 18. Compiler Diagnostics

Use a high level of compiler warnings for project-owned code.

Warnings must be resolved or explicitly justified.

Continuous integration must treat warnings as errors for project-owned
code.

Third-party code must not be required to follow project-specific warning
policies.

Avoid globally disabling diagnostics to conceal local problems.

Compiler-specific diagnostic settings must be applied appropriately
to the corresponding toolchain.

## 19. Testing and Benchmarks

C++ test and benchmark functions use PascalCase.

Test names must communicate the behavior being verified.

Benchmark names must communicate the operation or characteristic
being measured.

Examples:

- `TestResourceRegistration`
- `TestInvalidResourceIdentifier`
- `TestUnauthorizedExecution`
- `BenchmarkNativeInvocation`

Tests must verify observable behavior and applicable contracts.

Introduce tests alongside implementation.

Tests should be reproducible and independent of unnecessary environmental
assumptions.

Cover successful execution, relevant failures and boundary conditions.

Security, concurrency, compatibility and resource lifetime guarantees
must be tested when applicable.

Performance claims must be supported by appropriate measurements.

External testing frameworks may impose additional naming or declaration
requirements.

## 20. Version Control

Commits must be small, coherent and understandable.

Commit messages must be written in English and describe the actual
change.

Do not commit generated build artifacts, machine-specific configuration
or secrets.

Documentation and tests must be updated when changes affect their
corresponding contracts.

The main branch must be protected.

## 21. Exceptions and Evolution

Coding standards may be refined when actual development requirements
justify a change.

Exceptions must have a meaningful technical justification.

For an identifier category not explicitly covered by these standards,
apply the convention corresponding to its semantic role, scope and
language requirements.

If no existing convention is sufficient, document and resolve the
ambiguity without introducing unnecessary specialized rules.

Established public contracts must not be broken merely to satisfy
cosmetic naming or formatting preferences.

Changes to these standards must remain documented and versioned.

## 22. References

- [Foundation Decisions](foundation-decisions.md)
- [Project Overview (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/README.md)
- [Formatting Configuration (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/.clang-format)
- [Editor Configuration (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/.editorconfig)
- [Git Attributes (repository)](https://github.com/GProcess/universal-engine/blob/04464a5774da66dc889e2bddfc65e8752ec9157f/.gitattributes)
