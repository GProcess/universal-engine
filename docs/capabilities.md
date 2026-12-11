# Capability catalog

## Current capabilities

| Capability | Status | Available interface | CTest coverage |
| --- | --- | --- | --- |
| Display usage | Implemented | CLI `--help` or invocation without arguments | `cli_help`, `cli_no_args` |
| Report the engine version | Implemented | CLI `--version` and C++ `universal::version()` | `cli_version`, `core` |

GitHub Actions runs [3](https://github.com/GProcess/universal-engine/actions/runs/48867607907) and
[4](https://github.com/GProcess/universal-engine/actions/runs/48868484250) passed all five bootstrap
tests, including `cli_invalid`, in Debug and Release on both `windows-latest` and `ubuntu-latest`.
This evidence applies to the bootstrap on those runners.

## Planned foundation capabilities

The System Provider is the first planned provider. The runtime owns the two controls below.
Identifiers are proposed and may change during contract design. Platform availability and test
coverage will be recorded as implementations are verified.

| Proposed identifier | Planned operation | Responsible component | Status |
| --- | --- | --- | --- |
| `system.os.read` | Read OS name, version, and architecture | System Provider | Planned |
| `system.cpu.read` | Read static CPU information | System Provider | Planned |
| `system.memory.read` | Read total and available physical memory | System Provider | Planned |
| `system.uptime.read` | Read system uptime | System Provider | Planned |
| `system.hostname.read` | Read the hostname | System Provider | Planned |
| `system.info.read` | Read aggregated system information | System Provider | Planned |
| `runtime.logging.level.set` | Temporarily change the logging level | Runtime | Planned |
| `runtime.shutdown` | Request graceful daemon shutdown | Runtime | Planned |

See the [capability and resource model](architecture/core-contracts.md#capabilities-and-resources)
for the relationship between this catalog and runtime discovery.

## Domain taxonomy

Use the following domain families to organize the catalog. A family can contain capabilities at
different stages of development. Extend the taxonomy for new and user-defined domains.

| Family | Example scope |
| --- | --- |
| Systems and devices | Operating systems, hardware, firmware, processes, services, applications |
| Storage and data movement | Files, storage, backup, synchronization, recovery |
| Connectivity and remote operation | Networking, telecommunications, cloud, remote access, device control |
| Development and infrastructure | Software development, infrastructure, virtualization, containers |
| Automation and orchestration | Workflows, scheduling, events, integration |
| Security and privacy | Security, identity, privacy, observability |
| Media, entertainment, and creative work | Gaming, entertainment, audio, video, multimedia, creative tools, digital content |
| Collaboration and personal work | Communication, collaboration, productivity, knowledge management |
| AI, data, and technical computing | Artificial intelligence, data processing, analytics, mathematics, science, engineering |
| Connected and physical systems | Robotics, IoT, embedded systems, home automation, energy management |
| Sector integrations | Education, commerce, finance, healthcare, industrial systems |

## Status and expansion policy

- **Implemented.** The capability works, is documented, and has relevant tests for the declared
  provider and platform scope.
- **Planned.** The capability has a defined direction and is unavailable for use.
- **Experimental.** An implementation is available for evaluation, with documented limitations
  and stability expectations.
- **Unsupported.** The capability is unavailable in the stated scope. Record the known reason
  and any applicable platform or provider limits.

Add entries when there is a concrete implementation, plan, or support decision to document.
Describe each capability's contract, available providers, required permissions, lifecycle status,
and tested platform coverage. Record relevant software, protocol, hardware, and licensing limits.
Allow multiple providers for the same contract where useful and record status per provider or
platform wherever it varies. Prefer an adapter when existing software can fulfill the contract.

A future machine-readable form of this catalog should capture capability identifiers, input and
output schemas, and the same provider, compatibility, permission, and status information.
