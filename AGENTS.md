# Universal Engine development instructions

- Write source code, comments, documentation, and commit messages in English.
- Read the [contribution standards](CONTRIBUTING.md) and check Git status before editing. Preserve
  existing user changes and keep the diff focused on the assigned task.
- Check the [architecture overview](docs/architecture/overview.md) and its linked ADRs and
  specifications before changing contracts or introducing a dependency. Get foundational changes
  and decisions on listed open questions reviewed before implementation.
- Keep the C++23 core portable. Follow the repository's naming, formatting, ownership, and error
  handling conventions. Implement concrete use cases with the simplest design that meets their
  requirements.
- Review the [threat model](docs/security/threat-model.md) for security-sensitive changes. Identify
  permissions and trust boundaries, validate inputs, and account for resource usage and failure paths.
- Update the relevant documentation and [capability catalog](docs/capabilities.md) when behavior or
  support changes. Follow the
  [visual documentation standard](CONTRIBUTING.md#visual-and-interactive-documentation).
  Use the [roadmap](ROADMAP.md) for sequencing and the catalog for current status.
- Run the applicable configure, build, and test presets and `git diff --check`. Review new files
  separately and report actual results, skipped checks, and blockers.
- Obtain explicit authorization before committing, pushing, or publishing.
