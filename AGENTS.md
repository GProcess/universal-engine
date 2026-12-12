# Universal Engine development instructions

- Write source code, comments, documentation, and commit messages in English.
- Read the [contribution standards](CONTRIBUTING.md) and check Git status before editing. Preserve
  existing user changes and keep the diff focused on the assigned task.
- Check the [architecture overview](docs/architecture/overview.md) and its linked ADRs and
  specifications before changing contracts or introducing a dependency. Obtain owner approval for
  foundational changes and unresolved design decisions before implementation. Decide routine
  details within accepted contracts.
- Keep the C++23 core portable. Follow the repository's naming, formatting, ownership, and error
  handling conventions. Implement concrete use cases with the simplest design that meets their
  requirements.
- Review the [threat model](docs/security/threat-model.md) for security-sensitive changes. Identify
  permissions and trust boundaries, validate inputs, and account for resource usage and failure paths.
- Update the relevant documentation and [capability catalog](docs/capabilities.md) when behavior or
  support changes. Follow the
  [visual documentation standard](CONTRIBUTING.md#visual-and-interactive-documentation).
  Use the [roadmap](ROADMAP.md) for sequencing, the catalog for current status, and the
  [Capability Atlas](docs/vision/capability-atlas.md) for prospective domains.
- Run the applicable configure, build, and test presets and `git diff --check`. Review new files
  separately and report actual results, skipped checks, and blockers.
- Apply [DOC001](docs/design/DOC001.md) and the [impact checklist](CONTRIBUTING.md#documentation).
  Record affected IDs and scoped evidence or explain why readers and contracts are unaffected.
  Run `python3 -B -m unittest discover -s tools/docs` and `python3 -B tools/docs/validate.py`
  (use `python` on Windows). Report warnings, review limits and pending integration evidence.
- Obtain explicit authorization before committing, pushing, merging, or publishing.
