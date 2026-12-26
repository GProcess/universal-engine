#!/usr/bin/env python3
"""Measure same-runner process wall time; do not infer CPU or RSS."""
import argparse
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    build = args.build.resolve()
    suffix = ".exe" if (build / "universal-engine.exe").exists() else ""
    legacy = build / ("universal-engine" + suffix)
    host = build / ("universal-engine-host" + suffix)
    version = (build / "host-release-version.txt").read_text().strip()
    with tempfile.TemporaryDirectory() as directory:
        config = Path(directory) / "config.json"
        config.write_text('{"schema":1}', encoding="utf-8")
        cases = [
            ("legacy-version", [legacy, "--version"], "Universal Engine " + version),
            ("host-version", [host, "--version"], "Universal Engine Host " + version),
            ("host-default", [host, "check"], "Host check: OK"),
            ("host-file", [host, "check", "--config", config], "Host check: OK"),
        ]
        samples = {name: [] for name, _, _ in cases}
        for iteration in range(16):
            for name, command, expected in (cases if iteration % 2 == 0 else reversed(cases)):
                start = time.perf_counter_ns()
                result = subprocess.run(command, capture_output=True, text=True, timeout=5,
                                        check=True)
                elapsed = time.perf_counter_ns() - start
                if result.stdout != expected + "\n" or result.stderr:
                    raise RuntimeError(f"Incorrect result: {name}")
                if iteration:
                    samples[name].append(elapsed / 1e6)
        for name, values in samples.items():
            print(f"{name}: n={len(values)} min={min(values):.3f} "
                  f"median={statistics.median(values):.3f} max={max(values):.3f} ms")
    print(f"Executable bytes: legacy={legacy.stat().st_size} host={host.stat().st_size}")


if __name__ == "__main__":
    main()
