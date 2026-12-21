# Unified versioning

Approved: 2026-12-21.

## Public release version

Universal Engine and future Universal ecosystem products use a common semantic release version: MAJOR.MINOR.PATCH. The existing Universal Engine version is the initial shared reference. At adoption, the official and development versions are 0.2.0. This is a historical snapshot, not another version authority: for Universal Engine, the project version in CMakeLists.txt defines the build version; the published release tag identifies the official release.

- Before 1.0.0, public interfaces may evolve as documented by the existing product compatibility policy.
- At and after 1.0.0, incompatible changes to declared public contracts require a major version change; compatible new functionality requires a minor change; compatible fixes require a patch change.
- An ecosystem release aligns the public release version of participating, available products. A component that has not been released is not assigned a fictitious release. A shared version does not imply identical feature sets or universal interoperability.
- Future product packaging, release coordination and compatibility matrices will be designed when needed. No annual release requirement and no additional pre-V1 development product are introduced here.
- Official releases require explicit maintainer approval and applicable qualification. This policy does not retag or republish historical releases.

## Technical identities

API, ABI, protocol, schema, format and other technical contract versions remain independently meaningful where compatibility requires them. The common public release version does not replace these identities or change existing approved contracts. Compatibility must be established by the relevant contracts, not merely by matching release numbers.

## Development governance

The active workflow, architecture documents, roadmap, instructions and continuity records describe the product and development process at a Git revision. They do not have a separate public semantic version. Identify their exact state by commit SHA, and record material changes in the dated [workflow changelog](CHANGELOG.md) and pull requests. Preserve historic numbered workflow revisions as history only. Updating governance or documentation does not itself require a release, tag or product version increment.

See [the development workflow](WORKFLOW.md) and [the roadmap](../docs/roadmap.md).
