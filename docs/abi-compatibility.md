# ABI Compatibility and Negotiation

Task 052, M05. The optional C++23 header `ue/abi/Compatibility.hpp`
adapts the unchanged [C ABI foundation](native-c-abi.md).
It does not load modules, establish trust or grant authority.

## Selection and validation

The caller supplies an ordered, borrowed span of acceptable versions
and an already approved, live `ue_abi_extension_query_fn`.
Only ABI 1.0 has an implemented representation contract. Unknown
preferences are skipped, duplicate known preferences are not retried,
and an empty or wholly unknown sequence is refused without calling
the producer. A null query is rejected before selection. At most one
producer call is possible with the current set of known contracts.
No future version, automatic minor-version compatibility or conversion
is inferred. When additional contracts are implemented, only an explicit
compatibility refusal may permit a different known preference.

```mermaid
flowchart TD
    Start["Trusted query and ordered preferences"] --> Select["Select known contract"]
    Select -->|None| Refuse["Selection failure"]
    Select -->|ABI 1.0| Call["Synchronous query into local 12-byte descriptor"]
    Call -->|Nonzero status| Failure["Verify unchanged output and classify status"]
    Call -->|Zero status| Validate["Validate capacity, size and version"]
    Validate -->|Valid| Success["Return descriptor by value"]
    Validate -->|Invalid| Invalid["Validation failure"]
```

`ValidateAbiDescriptor` accepts a live readable descriptor and the
established available capacity. It first rejects an unknown contract
or capacity below 12, then requires the exact ABI 1.0 size and matching
major/minor. A larger available capacity does not authorize reading
an unknown tail. `NegotiateAbi` always supplies exactly 12 bytes in a
zero-initialized local object. It checks all three fields for observable
changes on nonzero status. A producer which changes and restores the
same values cannot be detected by this check.

## Results and ownership

The result is `std::expected<SAbiNegotiation, SAbiFailure>`, not a C
ABI representation. Success owns a descriptor value and attempt count.
Failure identifies selection, query or validation, the reason, requested
version and raw status when present, and the number of calls (0 or 1).
A nonzero status other than the documented values is unknown failure.
A changed failure output is a validation failure even if its status
was a compatibility refusal. A malformed successful output is never
published. No implicit retry of producer or validation errors occurs.

The preference span and entry point are borrowed only during the call.
The caller ensures the entry point remains executable and the sequence
is live and unmodified. No pointer is retained, no dynamic allocation
is required and no global registry or worker is introduced. This is
not an arbitrary pointer validator or a sandbox: trusted code may
misbehave outside the ABI contract. A native crash or a C++ exception
escaping the noexcept boundary is not recoverable by this adapter.

## Qualification

The installed example separately compiles the existing C producer and
a C++ negotiation consumer. Native tests exercise the real producer,
empty and unknown preferences, duplicate preferences, null queries,
known/unknown statuses, each modified field on failure, malformed sizes
and versions, and all capacities below 12. Static checks verify
constexpr layout validation and noexcept. Tests do not simulate
additional supported ABI versions. Separate timing and allocation
executables compare successful, incompatible and malformed responses
with manual equivalent validation, using identical preferences and
producer operations, seven timing samples, no timing threshold and a
positive C++ allocation control. Allocation tracking does not intercept
every native allocator. No dynamic loading cost or confinement claim.
