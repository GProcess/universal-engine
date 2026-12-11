# ADR 0008 Performance and technology evolution

**Accepted architectural decision** · Implementation planned · Round 09

Use C++23 as the initial baseline. Adopt newer standards and toolchains after validating the
relevant compilers, standard libraries, dependencies, and targets. Manage dependency baselines,
controlled upgrades, migrations, and retirements through review and reproducible validation.

Prioritize correctness, security, and simplicity. Prefer low idle overhead and pay-for-what-you-use
design. Use measurements to justify optimization, limits, and regression thresholds. Evaluate and
report the first release's aspirational targets alongside reproducible results.

This gives the project a way to adopt improvements without raising the cost of the minimal engine
prematurely. The [performance specification](../architecture/performance.md) defines measurement
scope and targets. The [contribution guide](../../CONTRIBUTING.md#technology-evolution) records how
technology changes are reviewed. This extends [ADR 0001](0001-foundations.md).
