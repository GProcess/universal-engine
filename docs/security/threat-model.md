# Initial threat model

Protect credentials, personal data, command execution, configuration, extension integrity and availability. Treat remote peers, external applications, imported data and third-party extensions as potentially untrusted.

Planned controls: authenticated local IPC, explicit capability authorization, least privilege, bounded inputs and queues, secure secret storage, signed update verification, audit records with secret redaction, and process isolation for untrusted native code. Network listeners must not be enabled by default without a defined trust model.

Threats include unauthorized invocation, privilege escalation, malicious plugins, dependency compromise, path traversal, replay, resource exhaustion and sensitive log disclosure. Each new subsystem must document its trust boundaries and test relevant abuse cases.

Current scope: the bootstrap CLI accepts only help and version flags. No daemon, IPC, plugin loading, network listener or credential storage exists yet. The planned controls are not claims of implemented security.
