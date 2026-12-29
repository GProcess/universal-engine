# Task 105 — Representative applications

The maintainer approved [RA-105-01–04](https://github.com/GProcess/universal-engine/pull/145#issuecomment-8192827282)
(all A) on 2026-12-29. [Task 104 closure](https://github.com/GProcess/universal-engine/pull/145#issuecomment-8193077912)
satisfies the prerequisite at `e3fd0351897898a8218d9e3c76a2d4b3ada7c4a8`.
The [proposal](https://github.com/GProcess/universal-engine/pull/145#issuecomment-8192558314)
records alternatives and tradeoffs. Preserve 1.1.0, installed profiles, public
contracts, scalar paths and the separate installation and publication gates.

## Application boundaries

The [examples](../../examples/interop/README.md) use distinct input and plan
identities `sample.measurements` and `sample.logs`. All contribution, contract,
semantic and representation versions are 1.0.0. The host parses one schema 2
sequence, checks every immediate edge and validates exact type associations.
The deployment additionally checks the full definition, entry, expanded sites,
node names, routes, offers, versions and adapter. No valid prefix may return
unredacted data. Both applications use the same host, parser executable,
worker and embedded guest.

| Stage | Measurements | Logs |
| --- | --- | --- |
| Native | sample.validate_ms | sample.validate_logs |
| Lossless adapter | sample.utf8 with measurement identity | sample.utf8 with log identity |
| Rust process | sample.read_ms | sample.count_events |
| Wasm worker | sample.group | sample.group |

The independently compiled native validator checks bytes and row boundaries
without editing the frame. The adapter changes representation only. The Rust
functions explicitly reduce text to `sample.addends`. They preserve exact keys
and discard log messages before grouping. They never reinterpret existing
domain records or ask the host to accept a lossy adapter. The unchanged guest
emits `sample.grouped` after checked addition.

The noncopyable deployment owns policy contexts and stable specifications.
The native code is linked into this example only and uses the existing C ABI.
The host owns the active lease through cleanup. Only the private build owner
can supply executable identities and protect the stage and dependencies.
Hashes check consistency. They confer no trust or confinement. Process,
endpoint, guest and offer checks remain separate. Single-command policy is
fixed for this trial. There is no application effect, automatic installation,
arbitrary program input or independently granted leaf command.

## Qualification

The ordinary host test covers native ABI refusal, input validation, exact
bounds and output preservation without Rust. The explicit GCC and MSVC
Release path adds parser tests and independent Python wire checks, including
cross-domain substitutions, truncation, message removal, limits, overflow,
dispatch counts and cleanup. The direct C++ benchmark is specific to its
generated valid workload. Compare the same 128 rows and exact result in
15 alternating pairs after warm-up. Isolate selection from direct parsing
and grouping and from mixed execution including process setup and cleanup.
Exclude deployment construction, plan I/O, JSON and CLI serialization.
Separate timing and host allocation executables include a positive allocation
control in the latter. No child allocation or controlled latency claim.
See the PR for actual evidence. Tasks 106–108 retain security and resource
review, installation and integrated qualification.
