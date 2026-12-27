#!/usr/bin/env python3
"""Measure same-runner process wall time; do not infer CPU or RSS."""
import argparse
import hashlib
import json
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
        # Test-only executable, with independently hashed build artifacts.
        fixture = build / ("ue_host_discovery_tests" + suffix)
        base = build / ("ue_host_base.dll" if suffix else "libue_host_base.so")
        child = build / ("ue_host_child.dll" if suffix else "libue_host_child.so")
        marker = Path(directory) / "probe"
        marker.with_suffix(".json").write_text(json.dumps({
            "schema": 1, "contribution": {"id": "demo.scalar", "version": "1.1.0"},
            "contract": {"id": "demo.scalar_contract", "version": "1.0.0"},
            "inputs": {"input": {"type": "uint64", "value": "41"}}, "timeout_ms": 60000,
        }), encoding="utf-8")
        invoke = [fixture, "invoke", base, hashlib.sha256(base.read_bytes()).hexdigest(),
                  child, hashlib.sha256(child.read_bytes()).hexdigest(), marker]
        record = json.dumps({
            "schema": 1, "ok": True, "code": "ok", "phase": "complete",
            "deadline_expired": False, "native_code_may_have_run": True,
            "producer_called": True, "managed_effect": "none", "cleanup": "complete",
            "outputs": {"output": {"type": "uint64", "value": "42"}},
        }, separators=(",", ":"))
        cases = [
            ("legacy-version", [legacy, "--version"], "Universal Engine " + version),
            ("host-version", [host, "--version"], "Universal Engine Host " + version),
            ("host-default", [host, "check"], "Host check: OK"),
            ("host-file", [host, "check", "--config", config], "Host check: OK"),
            ("fixture-invoke", invoke, record),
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
