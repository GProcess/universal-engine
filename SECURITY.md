# Security policy

## Report privately

Use **Report a vulnerability** on the
[Universal Engine security advisories page](https://github.com/GProcess/universal-engine/security/advisories).
Sign in to GitHub first. If the private form is unavailable, request
that the maintainer enable private reporting without disclosing any
details. Keep vulnerability reports out of public issues, discussions,
pull requests and commit messages.

Include the version or commit, operating system, compiler, affected
profile, required permissions and observed impact. Describe the
expected behavior and how the maintainer can reproduce the problem
safely. Remove credentials, personal information, private paths and
unrelated logs. Only use systems and data you are authorized to test.

## Scope

The maintainer reviews reports against the latest stable release and
the current main branch. Reports about older versions are welcome
when the issue may still apply. Fixes for older versions and specific
response or resolution times are not guaranteed.

## Handling and disclosure

The maintainer reviews the report privately, confirms the relevant
versions and configurations, assesses impact and coordinates with the
reporter and affected upstream maintainers as needed. When a fix is
needed, the maintainer prepares a correction or mitigation, validates
it against the affected profiles and coordinates disclosure with the
reporter. Please agree on timing before sharing technical details.

Public guidance should identify affected versions, mitigation steps
and fixed versions when available. Credit is subject to the reporter's
consent. Release publication follows the separate release approval process.

## Dependency maintenance

The maintainer reviews dependency changes and security notices before
each publication and when a relevant advisory is reported. This includes
runtime prerequisites, optional integrations, build tools and GitHub
Actions. Affected configurations require a documented update, mitigation
or supported explanation of why the issue does not apply. Users should
keep their operating system, compiler runtimes and selected third-party
libraries current.
