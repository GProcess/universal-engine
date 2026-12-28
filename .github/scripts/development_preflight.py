#!/usr/bin/env python3
"""Development-only checks. Never grants integration qualification."""
import argparse
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess

from benchmark_shards import partition, target_plan, verify_outputs

SHA = re.compile(r"[0-9a-f]{40}\Z")
POLICY_TESTS = {
    ".github/scripts/test_impact.py",
    ".github/scripts/test_reuse_qualification.py",
    ".github/scripts/test_workflow_tools.py",
    ".github/scripts/test_windows_distribution.py",
    ".github/scripts/test_linux_distribution.py",
    ".github/scripts/test_development_preflight.py",
}
ALLOCATION_INPUTS = {
    ".github/scripts/benchmark_shards.py",
    ".github/scripts/test_benchmark_shards.py",
}
BOUNDARY_INPUTS = {
    "src/interop/BoundedData.hpp",
    "tests/BoundedDataTests.cpp",
    "benchmarks/BoundaryBenchmarks.cpp",
}
ALLOCATION_TESTS = {
    "ue.bounded_data_allocation": "ue_bounded_data_allocation_tests",
    "ue.invocation_allocation_failure": "ue_invocation_allocation_failure_tests",
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def git(*args):
    return subprocess.check_output(["git", *args])


def parse_changes(raw):
    require(raw.endswith(b"\0") and raw, "Empty or invalid change inventory")
    fields = raw.split(b"\0")[:-1]
    require(len(fields) % 2 == 0, "Incomplete change inventory")
    rows = []
    for header, name in zip(fields[::2], fields[1::2]):
        require(header.startswith(b":"), "Invalid change header")
        old, new, _, _, status = header[1:].decode("ascii").split()
        path = name.decode("utf-8")
        require(path and not path.startswith("/") and "\\" not in path
                and all(part not in ("", ".", "..") for part in path.split("/"))
                and all(ord(c) >= 32 and ord(c) != 127 for c in path),
                "Unsafe change path")
        rows.append((old, new, status, path))
    require(len({row[3] for row in rows}) == len(rows), "Duplicate change path")
    return rows


def documentation(path):
    return path in {"README.md", "AGENTS.md"} or (
        path.startswith(("development/", "docs/")) and path.endswith(".md"))


def classify(rows):
    require(rows, "No development changes to validate")
    if any((old, new, status) not in {
            ("000000", "100644", "A"), ("100644", "100644", "M")}
           for old, new, status, _ in rows):
        return "broad"
    paths = {path for _, _, _, path in rows if not documentation(path)}
    if paths <= POLICY_TESTS:
        return "policy"
    if paths <= ALLOCATION_INPUTS:
        return "allocation"
    if paths <= BOUNDARY_INPUTS:
        return "boundary"
    return "broad"


def plan():
    head = git("rev-parse", "HEAD").decode().strip()
    require(SHA.fullmatch(head) and head == os.environ["GITHUB_SHA"]
            and os.environ["GITHUB_EVENT_NAME"] == "push"
            and os.environ["GITHUB_REF"].startswith("refs/heads/dev/"),
            "Unexpected development event or checkout")
    bases = git("merge-base", "--all", "refs/remotes/origin/main", head).decode().split()
    require(len(bases) == 1 and SHA.fullmatch(bases[0]), "Missing or ambiguous development base")
    base = bases[0]
    rows = parse_changes(git("diff", "--raw", "--no-renames", "-z", base, head, "--"))
    profile = classify(rows)
    print("Development plan: " + json.dumps(
        {"base": base, "head": head, "profile": profile, "paths": [r[3] for r in rows]},
        sort_keys=True))
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        output.write(f"profile={profile}\nbase={base}\n")


def allocation_targets(graph):
    groups = partition(graph["all"])
    selected = []
    for target in ALLOCATION_TESTS.values():
        candidates = [p for p in groups["allocation"]
                      if PurePosixPath(p).name in (target, target + ".exe")]
        require(len(candidates) == 1, f"Missing or ambiguous allocation-shard target: {target}")
        selected.extend(candidates)
    return sorted(selected)


def verify_inventory(actual, expected):
    require(len(actual) == len(expected) and set(actual) == set(expected),
            f"Unexpected development CTest selection: {actual}; expected {sorted(expected)}")


def tests(build, names):
    # These are fixed repository-owned names, not user-provided regexes.
    expression = "^(" + "|".join(name.replace(".", "[.]") for name in sorted(names)) + ")$"
    command = ["ctest", "--test-dir", str(build), "-C", "Release", "-R", expression]
    inventory = json.loads(subprocess.check_output([*command, "--show-only=json-v1"]))
    verify_inventory([row["name"] for row in inventory["tests"]], names)
    subprocess.run([*command, "--output-on-failure", "--no-tests=error"], check=True)


def build_targets(build, targets):
    subprocess.run(["cmake", "--build", str(build), "--parallel", "3",
                    "--target", *targets], check=True)


def allocation(build):
    # Use the same actual Ninja graph and partition as hosted MSVC qualification.
    graph = target_plan(lambda node: subprocess.check_output(
        ["ninja", "-C", str(build), "-t", "query", node], text=True))
    selected = allocation_targets(graph)
    print("Development allocation-shard test targets: " + json.dumps(selected), flush=True)
    build_targets(build, selected)
    verify_outputs(build, selected, graph)
    tests(build, ALLOCATION_TESTS)


def boundary(build):
    build_targets(build, ["ue_bounded_data_tests", "ue_bounded_data_allocation_tests"])
    tests(build, {"ue.bounded_data", "ue.bounded_data_allocation"})
    # The programs contain correctness and allocation assertions. Timing is diagnostic.
    for target in ("ue_run_boundary_allocation_benchmarks", "ue_run_boundary_benchmarks"):
        build_targets(build, [target])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    modes.add_parser("plan")
    for mode in ("allocation", "boundary"):
        modes.add_parser(mode).add_argument("build", type=Path)
    args = parser.parse_args()
    if args.mode == "plan":
        plan()
    else:
        {"allocation": allocation, "boundary": boundary}[args.mode](args.build.resolve())
