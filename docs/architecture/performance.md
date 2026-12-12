# Performance and resource budgets

**Accepted engineering principles** · Aspirational targets are unmeasured

[ADR 0008](../decisions/0008-performance-and-technology-evolution.md) records the approach to
technology and performance changes.

## Engineering principles

- Prioritize correctness, security, and simplicity. Optimize based on measurements. Prefer
  event-driven work where appropriate, minimize idle CPU and wakeups, and keep inactive features
  inexpensive. Apply pay-for-what-you-use design.
- Start with standard allocators, native types, RAII, and explicit ownership. Introduce custom
  allocators, SIMD, lock-free techniques, or other low-level optimization only when measurements
  demonstrate benefits. Evaluate LTO, PGO, and other build optimizations progressively.
- Introduce configurable budgets and enforceable resource limits where justified and feasible.
  Add caches only with evidence of a benefit. Bound their size and document invalidation.
- Add reproducible benchmarks with critical components. Prefer existing profiling tools and
  targeted instrumentation. Track regressions and establish CI thresholds once measurements are
  reliable. Consider energy where relevant and measure the overhead of security controls while
  preserving fundamental protections.

## Aspirational v0.1.0 targets

Evaluate these unmeasured engineering targets on the first minimal Release foreground daemon with
the initial System Provider and local IPC, without a network listener or external extensions. Report
the results and context during release qualification. Hard resource limits and release gates are
separate decisions.

| Measure | Aspirational target |
| --- | --- |
| Idle CPU | Approximately 0% |
| Resident memory | At most 20 MiB |
| Startup to readiness | At most 100 ms |
| Median local RPC overhead | At most 1 ms, excluding provider work |
| Minimal installation size | At most 10 MiB |
| Idle disk writes | Zero unnecessary writes, excluding required security and other necessary events |

## Measurement methodology

For each measurement, record the commit, build configuration, operating system, architecture,
hardware, compiler, toolchain, optimization flags, active components, and security profile. Record
the workload, concurrency, measurement period, and repetition strategy, including relevant
warm-up and idle conditions.

- Define the readiness boundary and start and stop points for latency. Report latency distributions
  with median and relevant percentiles. Keep local RPC overhead separate from provider work and
  state how it was isolated.
- Measure workload throughput where applicable and report the work completed per unit of time at
  the stated concurrency. Report throughput separately from latency and local RPC overhead.
- Define resident memory counters and what they include. Report Windows Working Set and Linux RSS
  with their platform-specific semantics, including material differences such as shared-page
  accounting. Compare like measurements within a platform before drawing cross-platform conclusions.
- Define CPU normalization, wakeup measurements, and idle observation windows. State the energy
  counter, scope, and sampling conditions when energy is measured.
- Measure binary size where applicable and identify the binaries measured. Report binary size
  separately from installation footprint. State what counts toward the footprint and how writes
  and required events were counted.

Publish contextualized measurements and visualizations where useful. Report uncertainty or missing
data and revisit budget and threshold choices once evidence is available. Exact benchmark harnesses,
enforced numeric budgets, and CI thresholds remain [open](overview.md#open-design-questions).
