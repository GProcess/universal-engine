# Task 089.2 — Documented SDK quickstart

Status: candidate increment; 089.2 is not closed.

[Approved M08 plan](m08-task-plan.md) · [089.1 audit](089-1-documentation-audit.md)
· [PR 106 closure](https://github.com/GProcess/universal-engine/pull/106#issuecomment-8065631242)

Base `82381d4f98e1b4bad081354d57d9aabee913395d`. F04 and the major-only version example are
addressed by a minimal independent CMake project in the installed
SDK guide. Require the exact selected package version and directory,
disable fallback search and verify the actual configuration path.
The program prints the linked engine's complete version. The guide
shows 0.6.0 as an example and tells the reader to substitute the
selected package identity. The comprehensive example command also
uses 0.6.0 rather than the obsolete 0.4.0.

## Executable documentation control

Extend the existing SdkTests.cmake procedure, without altering CI or
adding product dependencies. Read the actual delivered guide; extract
the named CMake and C++ blocks, write them to an independent consumer
directory, configure and build with the same compiler and configuration
as the SDK, execute and compare complete version output, then require
refusal of version 999.0.0 from the same package directory in a separate
build. Missing markers and wrong output fail. The test inherits the
existing installed and extracted SDK paths, including library-only
qualification, and does not replace any existing consumer.

## Observed focused development evidence

Original GCC artifact 17847177397, outer SHA-256
c82f2bae8a2c2aa15dac066eb598727e498cbd46ed761cda5e59f23512afd91d,
SDK SHA-256 d1d81850bd600e69cc5aaf00c373175836e1145c25d4c99f49df645befc80b28.
Verified both digests. Used the original library and headers with a
disposable copy of the proposed guide and the new test block, using
GCC 14.2.0, CMake 3.31.6, Ninja and Release on Linux x64. Built and ran
the newly compiled external application; output and exact-version
refusal passed. Fresh build directory with spaces and CRLF guide
passed; missing program marker and deliberately wrong version output
were refused. This is a focused compatible-environment control,
not full candidate packaging or all-toolchain qualification.
No execution of prebuilt downloaded executables.

The candidate requires the full current PR matrix, independent archive
audit and actual main integration qualification. Keep all existing tests;
no CI policy change, API/ABI change, package membership or release
version change. Complete the remaining API/ABI reference, visual and
developer experience gates before RC construction. No publication
authorized.
