# 089.3 — Guided installed examples

## Scope

Build on the qualified SDK quickstart and the reference inventory integrated
in PR 114. Provide an installed reader path from the standalone application
and minimal C++ consumer through typed composition, native extension
lifecycle, optional boundaries and troubleshooting. No new executable
example, package dependency, installed file or workflow is introduced.

## Source evidence

Reviewed the pinned main revision da9f7a072f6aa13fad77e7fcdef0de7d03aec823, including
`examples/sdk-consumer/CMakeLists.txt` (7b80a3f50e3b5e348d3822835634e71b03c96301),
`tests/SdkTests.cmake` (d9aa92be785f3174b7ab506590d8c260a9cb4caf), the installation manifest,
native loader and platform fixture fragments, and the main, composition,
sequence, structured control, recursive and point consumers.

The guide directs readers to existing compiled and qualified fixtures,
not newly written example code. Existing fenced blocks remain unchanged.
All added relative guide targets belong to the SDK profile. Named
consumer targets and options were checked against actual CMake definitions
and the SDK qualification driver. The documented output observations of
the six foundation and composition examples were checked against source.

Retained native/archive evidence: [PR 109 main qualification](https://github.com/GProcess/universal-engine/pull/109#issuecomment-8067409555).
Documentation-only qualification does not execute a new native consumer.
Fresh independent developer experience and the outstanding rendered
diagram checks remain necessary. No RC identity or release is authorized.
