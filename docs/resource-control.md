# Resource control and failure containment

The optional read mediation foundation reuses M03 protected invocations
and the bounded M06 boundary frame. It is not a native sandbox or an
admission receipt. Existing closed Windows and Linux profiles are unchanged.

The read protocol version 1.0.0 has separate request and reply semantic
identities, big-endian unsigned labels for session, resource and request
(each 64 bits), and a 32-bit requested byte count. Reply data follows the
24-byte echoed identity. The maximum read is 4096 bytes; unknown versions,
wrong identities, empty or oversized requests, excess reply bytes and
malformed frames are refused. Labels do not confer authority and are not
native handles. The host binds a private channel to a single resource and
chooses nonzero session/resource labels; session labels must not be reused
within the relevant host lifetime. Requests start at one and increase by one.

The host owns the file through a stable M03 ProtectedOperation with the
typed FileReadAccess operation. Resource acquisition is trusted and must
establish an ordinary file suitable for bounded sequential reads; no path
or native resource descriptor comes from the subject. M03 invocation
admission and live effect-time grants remain mandatory. A ReadSession
borrows the exact stable operation, owns the endpoint and serializes
operations on the calling thread. The host must keep the association alive,
not concurrently mutate it, and perform native supervision separately.

The session checks a monotonic deadline, per-request bytes, request count,
and total reserved bytes. The entire requested count is reserved before
the effect and is not refunded even for a short read or refusal at effect
time. This conservative policy bounds consumption without treating a failed
reply as rollback. A successful receipt means the host completed the read
and handed a full frame to the native transport, not proof of peer receipt.
A failure before the typed effect entered is not executed; a failure after
entry is indeterminate. Any failed exchange invalidates the channel. The
deadline is checked at boundaries; the synchronous native file read itself
is not guaranteed interruptible. No retry or ambient resource authority.

The separately selected LinuxReadProfileV1 and WindowsReadProfileV1 reuse
native isolation preparation and verification. Linux x86-64 admits only the
private stream on fd 5, with read/write restricted to that descriptor and no
resource descriptor transfer. Windows LPAC inherits only the private pipe
through its explicit handle list and provides its numeric channel handle in
the fixed environment. Closed profiles retain their original admission rules.
Both require a host-selected exact number of exchanges within the quota and
use a bounded supervision deadline. On exchange failure the channel is
invalidated and the native child is stopped and collected; cleanup errors are
reported separately from effect uncertainty. No automatic fallback or retry.
The paired Release benchmarks compare the trusted immutable snapshot path
against the public owned snapshot path with the same native child, two reads,
M03 invocation, policy gates and reply validation. Acquisition and setup are
outside the measured scope; seven interleaved pairs follow two warmups.

## Installed public declaration reference

The read protocol binds session, resource and request labels to bounded byte
counts; reply views borrow the encoded frame. ReadSession owns its endpoint and
limits, borrows the exact protected operation, and may serve only through the
synchronous ProtectedEffectAccess. Limits reserve request and byte budgets;
partial/uncertain results are not retried. Close is quiescent channel cleanup,
not subject termination. Linux and Windows read profiles are separate explicit
native admissions with exact host-selected resource, positive authorization and
environment evidence; no fallback from the closed isolation profiles. Receipts
and failures preserve native and read usage facts without granting arbitrary
filesystem access.

The following signatures are taken from the installed public headers;
implementation bodies, private members and internal detail declarations
are omitted. Defaults, ownership-related deleted overloads and explicit
exception specifications are retained. The mechanism rules above apply.

### ReadProtocol.hpp

Include `ue/resource/ReadProtocol.hpp`; namespace `ue::resource`.

- `inline constexpr SVersion ReadProtocolV1{1, 0, 0};`
- `inline constexpr std::size_t MaximumReadBytes = 4096;`
- `inline constexpr std::size_t ReadBodyLimit = MaximumReadBytes + 128;`
- `inline constexpr std::size_t ReadFrameCapacity = boundary::FrameHeaderSize + ReadBodyLimit;`

**struct SReadIdentity**

- `std::uint64_t Session = 0;`
- `std::uint64_t Resource = 0;`
- `std::uint64_t Request = 0;`
- `bool operator==(const SReadIdentity&) const = default;`

**struct SReadRequest**

- `SReadIdentity Identity;`
- `std::uint32_t Count = 0;`

**struct SReadReplyView**

- `SReadIdentity Identity;`
- `std::span<const std::byte> Bytes;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline TResult<std::size_t> EncodeReadRequest(const SReadRequest& request, std::span<std::byte> output) noexcept;`
- `[[nodiscard]] inline TResult<SReadRequest> DecodeReadRequest(std::span<const std::byte> input) noexcept;`
- `[[nodiscard]] inline TResult<std::size_t> EncodeReadReply(const SReadReplyView& reply, std::span<std::byte> output) noexcept;`
- `[[nodiscard]] inline TResult<SReadReplyView> DecodeReadReply(std::span<const std::byte> input, const SReadRequest& expected) noexcept;`

### ReadSession.hpp

Include `ue/resource/ReadSession.hpp`; namespace `ue::resource`.


**struct SReadLimits**

- `std::uint32_t PerRequest = 0;`
- `std::uint32_t Requests = 0;`
- `std::uint64_t TotalBytes = 0;`
- `execution::Deadline Deadline{};`

**struct SReadUsage**

- `std::uint32_t Requests = 0;`
- `std::uint64_t ReservedBytes = 0;`

**Namespace declarations (continued)**

- `enum class EReadOutcome { NotExecuted, Completed, Indeterminate };`

**struct SReadFailure**

- `EReadOutcome Outcome;`
- `std::error_code Error;`

**struct SReadReceipt**

- `SReadIdentity Identity;`
- `std::size_t Bytes;`

**struct SFileReadResult**

- `std::array<char, MaximumReadBytes> Bytes{};`
- `std::size_t Count = 0;`
- `bool Entered = false;`

**Namespace declarations (continued)**

- `[[nodiscard]] static inline TResult<void> CheckFileRead(const authority::FileReadAccess& file);`
- `[[nodiscard]] static inline TResult<void> PerformFileRead(authority::FileReadAccess& file, const std::uint32_t& count, SFileReadResult& result);`

**class ReadSession final**

- `ReadSession(boundary::LocalEndpoint endpoint, std::uint64_t session, std::uint64_t resource, SReadLimits limits, std::reference_wrapper<const authority::ProtectedOperation> operation) noexcept;`
- `ReadSession(const ReadSession&) = delete;`
- `ReadSession& operator=(const ReadSession&) = delete;`
- `ReadSession(ReadSession&&) = delete;`
- `ReadSession& operator=(ReadSession&&) = delete;`
- `[[nodiscard]] bool IsActive() const noexcept;`
- `[[nodiscard]] SReadUsage Usage() const noexcept;`
- `void Close() noexcept;`
- `[[nodiscard]] std::expected<SReadReceipt, SReadFailure> ServeOne(invocation::ProtectedEffectAccess& access, std::stop_token stop = {}) noexcept;`

### LinuxRead.hpp

Include `ue/resource/LinuxRead.hpp`; namespace `ue::resource`.

- `inline constexpr SVersion LinuxReadProfileV1{1, 0, 0};`

**struct SLinuxReadRequest**

- `SVersion Version{};`
- `isolation::SLinuxNativeRequest Native;`
- `std::uint64_t Session = 0;`
- `std::uint64_t Resource = 0;`
- `SReadLimits Limits;`
- `std::uint32_t Exchanges = 0;`

**Namespace declarations (continued)**

- `using LinuxReadAuthorize = bool (*)(const SLinuxReadRequest&, const authority::ProtectedOperation&, isolation::ELinuxNativePhase, void*) noexcept;`

**struct SLinuxReadPolicy**

- `LinuxReadAuthorize Authorize = nullptr;`
- `LinuxReadAuthorize Environment = nullptr;`
- `void* Context = nullptr;`

**struct SLinuxReadReceipt**

- `isolation::SLinuxNativeReceipt Native;`
- `SReadUsage Usage;`

**struct SLinuxReadFailure**

- `isolation::SLinuxNativeFailure Native;`
- `SReadUsage Usage{};`
- `std::optional<SReadFailure> Read;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline std::expected<SLinuxReadReceipt, SLinuxReadFailure> RunLinuxRead(const SLinuxReadRequest& request, SLinuxReadPolicy policy, std::reference_wrapper<const authority::ProtectedOperation> operation, invocation::ProtectedEffectAccess& access) noexcept;`

### WindowsRead.hpp

Include `ue/resource/WindowsRead.hpp`; namespace `ue::resource`.

- `inline constexpr SVersion WindowsReadProfileV1{1, 0, 0};`

**struct SWindowsReadRequest**

- `SVersion Version{};`
- `isolation::SWindowsLpacRequest Native;`
- `std::uint64_t Session = 0;`
- `std::uint64_t Resource = 0;`
- `SReadLimits Limits;`
- `std::uint32_t Exchanges = 0;`

**Namespace declarations (continued)**

- `using WindowsReadAuthorize = bool (*)(const SWindowsReadRequest&, const authority::ProtectedOperation&, isolation::EWindowsLpacPhase, void*) noexcept;`

**struct SWindowsReadPolicy**

- `WindowsReadAuthorize Authorize = nullptr;`
- `WindowsReadAuthorize Environment = nullptr;`
- `void* Context = nullptr;`

**struct SWindowsReadReceipt**

- `isolation::SWindowsLpacReceipt Native;`
- `SReadUsage Usage;`

**struct SWindowsReadFailure**

- `isolation::SWindowsLpacFailure Native;`
- `SReadUsage Usage{};`
- `std::optional<SReadFailure> Read;`

**Namespace declarations (continued)**

- `[[nodiscard]] inline std::expected<SWindowsReadReceipt, SWindowsReadFailure> RunWindowsRead(const SWindowsReadRequest& request, SWindowsReadPolicy policy, std::reference_wrapper<const authority::ProtectedOperation> operation, invocation::ProtectedEffectAccess& access) noexcept;`
