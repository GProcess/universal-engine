# Task 112 — Explicit checkpoint and recovery

The maintainer [approved CP-112-01–04 A](https://github.com/GProcess/universal-engine/pull/154#issuecomment-8225202064)
from the [checkpoint alternatives](https://github.com/GProcess/universal-engine/pull/154#issuecomment-8225098493)
after [Task 111 closure](https://github.com/GProcess/universal-engine/pull/154#issuecomment-8225093927).
Base `342893b2d17d95f2430af78a2b6d63e2ac8a375e`. Keep 1.2.0.
See the [operator procedure](../../docs/operational-architecture.md#explicit-checkpoint-example).

## State and ownership

The optional host implements a fixed input of eight effect-free assembly
checks. Each explicit resume owns a new foreground owner. Startup is a
readiness check. Exactly one successful submission with confirmed cleanup
and a stopped owner may advance the position. Inspection, initialization
and a completed position perform no assembly. No external profile or custom
configuration is accepted. No keys, endpoint, live state, identity grants,
session or unconfirmed operation can be serialized. A lost response requires
inspection. Repeating an effect-free check after interruption is safe here.
This example provides no general replay or exactly-once protocol.

## Private format

The record is exactly 40 bytes. All numbers are unsigned 32-bit little-endian.
Reject unknown identifiers, trailing bytes, nonzero reserved data and
out-of-range or inconsistent positions before constructing a host.

| Offset | Meaning |
| --- | --- |
| 0 | Four literal octets `UECP` |
| 4 | Schema 2, or documented schema 1 fixture |
| 8 | Workload 1, default foreground assembly with no producers |
| 12 | Input 1, ordered checks 0 through 7 |
| 16 | Effective maximum contributions, 64 |
| 20 | Count, 8 |
| 24 | Next index, 0 through 8 inclusive |
| 28 | Generation, index plus one in schema 2 |
| 32 | Reserved zero |
| 36 | CRC-32/ISO-HDLC over bytes 0 through 35 |

The [schema 1 fixture](../../tests/HostCheckpointTests.cpp) stores the
completed count at offset 24 and zero at 28. Derive generation from that
count on read. Write schema 2 only on the next confirmed advance. A finished
schema 1 record stays untouched. This fixture demonstrates migration and
makes no claim that an older release emitted it. Any new workload semantics,
inputs or effective settings need distinct identities. CRC detects accidental
corruption only. Generation comparison needs an independently trusted
expectation to detect rollback and cannot distinguish two identical workloads.

## Storage and evidence

Use one existing private local directory with trusted, stable ancestors.
All participants must respect the same exclusive directory lock. Hold it
through validation, execution, replacement and reread. Linux walks directory
descriptors without following links and uses nonblocking flock, exclusive
0600 staging, file fsync, renameat2 and directory fsync. Windows checks
fixed-drive components for reparse points and exclusively opens a regular,
empty, single-link `progress.lock`. Only initialization can create it.
The handle releases exclusion on exit and the empty file stays in place.
Windows stages a new file, calls FlushFileBuffers and requests same-volume
write-through MoveFileExW replacement. Never copy across volumes. Reject
multi-link records. Refuse ambiguous staging debris even when the previous
record validates. Never repair uncertain state automatically.

The directory and its ancestors must remain protected against hostile
mutation, mounts and aliases. The directory lock coordinates cooperating
processes. It cannot defend against malicious writers. The filesystem,
device and power-loss behavior determine lasting durability. Windows
write-through cannot establish the Linux directory synchronization guarantee.
No target is qualified for sudden power loss by a process exit test.

[Native tests](../../tests/HostCheckpointTests.cpp) exercise schema identity,
migration, malformed data, contention, redirection and injected boundary
failures. [Process tests](../../tests/HostCheckpointTests.cmake) interrupt
at nine boundaries from lock acquisition through readback and use fresh
processes for recovery. Separate local observations cover permission errors,
partial writes and simulated space exhaustion. Measure encoding, validation,
staging, synchronization and recovery separately. Record the platform,
sampling limits and actual outcomes with the PR.
