# Boundary representation and framing

Task 062, M06. Optional C++23 component
`ue/boundary/Frame.hpp`. The initial portable framing profile is
independent of the mandatory core, native ABI and transport. This is
not a universal serialization format or a business invocation protocol.

## Wire profile 1.0

All unsigned multi-byte fields are big-endian, without padding.
The 12-byte header contains ASCII UEBF (4), major (2), minor (2)
and body length (4). The body contains semantic ID length (2),
representation ID length (2), semantic version (three 32-bit
components), representation version (three 32-bit components),
semantic ID bytes, representation ID bytes and remaining payload bytes.
Identity grammar is the existing canonical qualified identity grammar;
each ID is limited to 255 bytes in this profile. Version 1.0 is the
only accepted framing version. Descriptor versions are independent.

The default body limit is 1 MiB; callers may select a limit from 34
bytes through 16 MiB. The limit excludes the header and does not
describe native allocator, transport or downstream memory consumption.
The parser rejects missing, extra or malformed bytes and never searches
for a replacement magic value. Check the header before allocating
storage for an incoming body. All length calculations precede access.

## Ownership and validation

SFrameView borrows immutable bytes and identity text; no implicit
native object reconstruction occurs. EncodeFrame writes into a
caller-provided nonoverlapping buffer, leaving it unchanged on
structural/capacity refusal; trailing bytes remain untouched.
DecodeFrame returns a view into exactly one complete frame.
CopyFrame explicitly copies validated structural bytes into an
owned vector; views must be reacquired after a move or mutation.

The structural parser does not establish semantic compatibility.
ValidatePayload requires a caller association that validates the
expected semantic identity/version and representation compatibility.
The reserved representations ue.boundary.bytes, ue.boundary.utf8
and ue.boundary.uint64_be use representation version 1.0.0; the
UTF-8 form validates Unicode scalar encoding (including U+0000),
and the integer is exactly eight big-endian bytes. Custom
representations require their own explicit validation in the
association. No native pointer, native structure layout or RTTI
identity is part of the framing format.

The caller preserves the lifetime and immutability of borrowed
storage and prevents overlapping encode input/output. No authority,
authentication, confidentiality or business effect is established
by successful framing.

## Qualification status

Initial independent golden-byte and generated-mutation tests,
truncation, invalid version and size cases, UTF-8 and integer
boundary tests are provided. The transport, child inheritance,
interruption, performance and complete integration qualification
remain outstanding until their evidence is recorded.
