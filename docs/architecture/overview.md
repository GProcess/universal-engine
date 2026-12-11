# Architecture

The engine aims to integrate arbitrary digital capabilities through typed contracts and providers, without requiring the core to understand every domain. The core must remain portable and small. Platform-specific code belongs behind explicit boundaries.

## Target boundaries

- Core: capability metadata, resource identity, action dispatch and lifecycle contracts.
- Runtime: scheduling, cancellation, bounded queues and provider lifecycle.
- Transport: authenticated local IPC first; remote communication is optional.
- Providers: native implementations and adapters for external applications.
- Clients: CLI and local API initially; graphical clients are undecided.

Trusted native extensions may use a versioned C ABI. Untrusted extensions must run in isolated processes or a suitably restricted WebAssembly runtime. Native in-process code is not a security sandbox.

These are target boundaries, not implemented subsystems. Introduce abstractions only when a concrete use case and tests justify them. Avoid polling, unbounded queues, unnecessary dependencies and always-on optional modules.

## Measurement

Measure idle CPU, resident memory, binary and installation size, startup latency and workload throughput. Record OS, hardware, compiler, build flags and active modules. No performance guarantee is made before measurements exist.
