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
MakeFrameView borrows an existing M03 RepresentationDescriptor and
payload, enforcing the framing limits without copying. DescribeFrame
explicitly reconstructs owned M03 descriptor metadata with canonical
identities and independent versions. Neither operation creates a native
association or establishes semantic compatibility.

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

## Public frame declarations

Include `ue/boundary/Frame.hpp`. All declarations below belong to
ue::boundary. The five inline constexpr size_t constants are
FrameHeaderSize (12), FrameMetadataSize (28), DefaultBodyLimit
(1 MiB), MaximumBodyLimit (16 MiB) and MaximumIdentitySize (255).
SFrameView is an aggregate of string_view SemanticId and
RepresentationId, SVersion SemanticVersion and RepresentationVersion,
and span<const byte> Payload. Its views do not own storage.

| Public function | Inputs and result |
| --- | --- |
| InspectHeader | Exact const byte span of one header and optional body limit; noexcept TResult<size_t> containing the body length. |
| EncodedSize | Const SFrameView reference and optional body limit; noexcept TResult<size_t> containing total frame bytes including header. |
| MakeFrameView | Const RepresentationDescriptor reference, const byte span and optional limit; noexcept TResult<SFrameView>. The const rvalue descriptor overload is deleted. |
| DescribeFrame | Const SFrameView reference; TResult<RepresentationDescriptor> with owned metadata, not a native association. |
| EncodeFrame | Const frame reference, mutable byte span and optional limit; noexcept TResult<size_t> giving bytes encoded. Input and output must not overlap. |
| DecodeFrame | Const byte span and optional limit; noexcept TResult<SFrameView> borrowing one exact complete frame. |
| CopyFrame | Const byte span and optional limit; TResult<vector<byte>> containing validated owned structural bytes. |
| IsUtf8 | Const byte span; constexpr noexcept bool checking scalar encoding. |
| ValidatePayload | Const frame reference, PayloadValidator and optional void pointer context; noexcept TResult<void> requiring an explicit semantic association. |
| EncodeUInt64 | uint64_t by value; constexpr noexcept array<byte, 8>. |
| DecodeUInt64 | Exact eight-byte const span; noexcept TResult<uint64_t>. |

All optional body limits default to DefaultBodyLimit. PayloadValidator
is a noexcept function pointer taking const SFrameView& and void* and
returning bool. The callback and context are synchronous borrowed inputs.
The three inline constexpr string_view representation identifiers are
BytesRepresentation, Utf8Representation and UInt64Representation,
with the wire identities specified above. The reserved profiles require
representation version 1.0.0. Validation still calls the supplied
association; custom representations do not bypass that requirement.
Allocation failures in owned descriptor or frame copying are reported
as not_enough_memory; those functions are not noexcept.

## Public local transport declarations

Include `ue/boundary/LocalEndpoint.hpp` for native transport and
`ue/boundary/FramedEndpoint.hpp` for framed transport. The progress
aggregate SLocalTransferProgress contains size_t Transferred (zero),
ETransferStop Stop (Completed), error_code Error (empty) and bool
ProgressKnown (true) by default. A default result is not proof that
a peer received or acted on data.

| LocalEndpoint operation | Result and boundary |
| --- | --- |
| Default construction, move construction and move assignment | noexcept; absent by default, unique native ownership on transfer. Copying is deleted. Destruction closes. |
| HasValue | noexcept bool observing native identifier presence. |
| Native | noexcept platform native identifier by value; borrowed, not transferred ownership or wire data. |
| Adopt | Static noexcept TResult<LocalEndpoint> from an explicitly admitted uniquely owned native identifier. On refusal the caller remains responsible for the identifier. |
| CreatePair | Static TResult<array<LocalEndpoint, 2>> owning both connected local endpoints. |
| Read, Write | Mutable/const byte spans respectively, optional stop token and monotonic deadline; noexcept SLocalTransferProgress for a native transfer. |
| Close | noexcept void, relinquishes the held endpoint; no reported close error. |

An invalid endpoint refuses transfer before the empty-buffer check;
an empty buffer on a valid endpoint returns zero completed bytes.
Adoption verifies applicable native type and inheritance constraints
but cannot prove all bootstrap assumptions, unique ownership or peer
trust. Do not separately close a borrowed Native identifier. Move,
close and destruction require quiescence.

| FramedEndpoint operation | Result and boundary |
| --- | --- |
| Explicit constructor | Takes LocalEndpoint by value and optional body limit, noexcept; owns the moved endpoint. Copy and move are not available. |
| HasValue | noexcept bool requiring valid endpoint, valid limit and no latched framing failure. |
| Send | Const encoded byte span, optional stop token and deadline; noexcept SLocalTransferProgress. Invalid frame refused before native writing. |
| Receive | Mutable vector<byte>&, optional stop token and deadline; SLocalTransferProgress. Clears caller vector first and returns structural bytes only on a complete frame. |
| Close | noexcept void; requires quiescence. |

Both directions default to an empty stop token and absent deadline.
No operation authenticates business semantics. Send/Receive refuse
an invalidated channel with not_connected. A known zero-progress
cancellation/expiry before a new frame begins is distinct from
partial or uncertain progress. Once framing is lost, close the
channel instead of retrying at an assumed byte offset. The atomic
failure latch does not replace caller serialization of each direction
or lifetime management.

## Qualification status

Initial independent golden-byte and generated-mutation tests,
truncation, invalid version and size cases, UTF-8 and integer
boundary tests are provided. The local transport and child bootstrap are implemented as described below.
The candidate includes paired benchmark programs and failure injection;
complete integration qualification is recorded separately in the PR.

## Local transport

The optional LocalEndpoint owns one native duplex stream endpoint.
CreatePair establishes a connected pair in the current process. Linux
uses AF_UNIX SOCK_STREAM with atomic nonblocking and close-on-exec flags,
poll and eventfd cancellation; writes suppress SIGPIPE. Windows uses a
single-instance duplex overlapped byte-mode named pipe with remote
clients rejected, a DACL granting the current token user access and
both connected process IDs checked against the creating process.
A competing connection or name collision is refused, not retried.
The initial host trust profile does not defend against an already
compromised same-user process. Windows consumers link Advapi32.

Read and Write return SLocalTransferProgress. Transferred counts confirmed
bytes. ProgressKnown is false when a failed or cancelled Windows overlapped
operation cannot establish the exact native transfer prefix; do not
interpret that count as an exact resume position. The caller serializes
each direction and can have one concurrent reader and writer.
No permanent worker or application queue is created. A stop callback
signals a native wait object; deadlines use the existing monotonic
clock. Readiness is checked before expiry. Windows cancellation drains
the exact overlapped operation before releasing its buffers; cleanup
may outlast a deadline. Failure is not confirmation of peer receipt.
The caller must quiesce all operations before move, close or destruction.

FramedEndpoint accepts one complete encoded frame per send, assembles one
frame per receive and validates the header before resizing caller-owned
storage. A partial interruption, unknown native progress, malformed frame or native
failure invalidates subsequent framed operations. Close the invalidated channel
after both directions are quiescent. An already active opposite direction
may complete; no rollback is implied. EOF between frames is distinct
from truncation. No automatic resynchronization, acknowledgement, retry
or implicit payload execution occurs.

## Trusted child bootstrap

ExternalProcess::LaunchWithEndpoint consumes a selected LocalEndpoint
and a prepared trusted process. In addition to existing admission and
abandonment checks, it requires explicit EndpointTransfer authorization
and a separate SEndpointTransferPolicy authorizing the exact selected
borrowed endpoint and process specification. No endpoint is inherited
when either authorization is absent or denied.
The extra decimal native token counts against the argument bounds.
On Windows only a temporary inheritable duplicate is added to the
controlled handle list; on Linux a close-on-exec duplicate above fd 3
is mapped to descriptor 3 before closing all higher descriptors.
The token is appended as the final argument; Linux uses 3. The parent
copy is closed on return, including refusal. Standard streams and other
existing process semantics are unchanged. The child can adopt an
explicitly received native endpoint, clearing inheritance, or use
equivalent independent platform code. Native token values are not
portable information and must not be sent in frames. Adoption requires
a trusted bootstrap and unique valid native ownership; it does not
authenticate arbitrary integers, establish isolation or grant business
authority. No additional handle inheritance, remote connection or
untrusted execution is authorized.

The independent external fixture reads and echoes a fixed portable frame
using native platform operations, without engine headers. The installed
SDK consumer exercises actual child communication and checks refusal,
expiry, cancellation, ownership, EOF, malformed and truncated framing.

The duplex and backpressure tests exchange large frames concurrently,
then deliberately withhold the receiver and require interruption and
invalidation rather than resumption at an uncertain byte position.

## Performance and allocation qualification

Separate Release timing and allocation executables disable IPO. Seven
alternating samples compare 16,384 scalar conversions and fixed-schema
frame round trips with independent specialized references in a separate
translation unit. The reference checks the complete fixed wire prefix,
while the generic codec validates arbitrary supported framing identities
and versions; this is not a comparison of two general-purpose codecs.
The two prepared native transfer workloads exchange 47 bytes and 32 KiB,
128 times per sample, with the same native primitives, deadlines and
verified data. Pair and buffer setup is excluded. No C++ allocation is
expected on these prepared paths; native kernel and library allocations
are not measured.

The separate child handoff workload compares seven complete admitted
native launch, fixed-frame echo, exit confirmation and release operations
with direct orchestration of the same low-level mechanism. Endpoint pair
and specification preparation are excluded; received frame allocation
and specification release are included. Failure injection exercises
owned descriptor construction, frame copying, receive allocation after
header consumption, any C++ pair construction allocations, and all
observed child-launch allocation attempts, with a positive control.
The independent child marker must be absent on prelaunch failure.
No arbitrary timing threshold or production latency guarantee applies.

The actual child echo verifies standard-stream control and refusal to
inherit an intentionally inheritable unrelated native sentinel. Raw
endpoint adoption verifies unique ownership and clearing inheritance.
Concurrent cancellation tests use a latch instead of sleep timing.

Task 063 defines a separate application-level [interaction protocol](external-session.md)
over this framing. Structural frame acceptance alone never admits a contribution or an effect.
