#!/usr/bin/env python3
"""Partition the complete Ninja default target graph and benchmark operations."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from provider_receipt import complete_list, data
from reuse_qualification import logs
from windows_distribution import clean_checkout, fingerprint, json_bytes

ROLES = ("native", "allocation", "timing")
HEX = re.compile(r"[0-9a-f]{64}\Z")
SHA = re.compile(r"[0-9a-f]{40}\Z")
RECEIPT = "MSVC benchmark shard receipt: "
EXECUTION = re.compile(
    r"-- Benchmark execution receipt: role=(native|allocation|timing);"
    r"plan=([0-9a-f]{64});allocation=([0-9]+);timing=([0-9]+);executed=([0-9]+)\Z")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(value):
    return hashlib.sha256(json_bytes(value)).hexdigest()


def default_targets(output, node="all"):
    """Read the actual prerequisites of a verified Ninja phony aggregate."""
    lines = output.splitlines()
    # Ninja may print its directory banner when invoked with -C.
    if lines and lines[0].startswith("ninja: Entering directory "):
        lines = lines[1:]
    require(lines[:2] == [node + ":", "  input: phony"] and "  outputs:" in lines,
            "Unexpected Ninja default target graph")
    end = lines.index("  outputs:")
    targets = []
    for line in lines[2:end]:
        require(line.startswith("    "), "Unexpected Ninja dependency indentation")
        name = line[4:]
        require(re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_./+-]*", name)
                and all(part not in ("", ".", "..") for part in name.split("/")),
                "Unsafe or unsupported default build target")
        targets.append(name)
    require(targets and len(targets) == len(set(targets)), "Missing or duplicate build targets")
    # Outgoing edges consume 'all'; they are not prerequisites of 'all'.
    # CMake/Ninja may expose an absolute-path phony alias on Windows.
    # Validate the query structure, but never include those consumers in
    # the default-build partition.
    for line in lines[end + 1:]:
        require(not line.strip() or (line.startswith("    ") and
                bool(line[4:].strip()) and not any(ord(c) < 32 for c in line[4:])),
                "Malformed Ninja outgoing edge")
    return sorted(targets)


def target_plan(query):
    """Expand CMake subdirectory all targets; keep the root partition intact.

    Every non-aggregate prerequisite must become a real file. An aggregate
    must have a nonempty, acyclic, verified phony prerequisite graph.
    """
    nodes = {}
    visiting = set()

    def expand(node):
        require(node not in visiting, "Cyclic Ninja aggregate dependency")
        if node in nodes:
            return
        require(len(visiting) < 16 and len(nodes) < 1024, "Oversized Ninja aggregate graph")
        visiting.add(node)
        graph = query(node)
        try:
            children = default_targets(graph, node)
        except ValueError:
            print("Rejected Ninja aggregate query:\n" + graph, flush=True)
            raise
        for child in children:
            if child == "all" or child.endswith("/all"):
                expand(child)
        visiting.remove(node)
        nodes[node] = children

    expand("all")
    return nodes


def verify_outputs(build, roots, plan):
    """Check all recursively required physical outputs, not phony names."""
    leaves = set()

    def visit(node):
        if node in plan:
            for child in plan[node]:
                visit(child)
        else:
            leaves.add(node)

    for target in roots:
        visit(target)
    for leaf in sorted(leaves):
        require((build / leaf).is_file(), "Missing default build output: " + leaf)
    return len(leaves)


def partition(targets):
    require(targets and len(targets) == len(set(targets)), "Invalid target inventory")
    groups = {role: [] for role in ROLES}
    for target in sorted(targets):
        name = target.rsplit("/", 1)[-1]
        if ("allocation_benchmarks" in name or "ue_invocation_allocation_failure_tests" in name
                or "ue_bounded_data_allocation_tests" in name):
            role = "allocation"
        elif "benchmark" in name:
            role = "timing"
        else:
            role = "native"
        groups[role].append(target)
    require(all(groups.values()), "Empty benchmark target partition")
    return groups


def execution_receipt(output, role):
    lines = [line for line in output.splitlines() if line.startswith("-- Benchmark execution receipt:")]
    require(len(lines) == 1, "Missing or duplicate benchmark execution receipt")
    match = EXECUTION.fullmatch(lines[0])
    require(match is not None and match[1] == role, "Wrong benchmark execution role")
    allocation, timing, actual = map(int, match.groups()[2:])
    counts = {"native": 0, "allocation": allocation, "timing": timing}
    require(allocation > 0 and timing > 0 and actual == counts[role],
            "Incomplete benchmark operation execution")
    return match[2], counts, actual


def validate(rows, revision):
    require(SHA.fullmatch(revision) and len(rows) == len(ROLES), "Incomplete benchmark receipts")
    roles = set()
    common = None
    for row in rows:
        require(set(row) == {"role", "revision", "toolchain", "target_plan", "targets",
                             "built", "operation_plan", "operations", "executed"},
                "Unexpected benchmark receipt fields")
        role = row["role"]
        require(role in ROLES and role not in roles and row["revision"] == revision
                and all(HEX.fullmatch(row[field]) for field in
                        ("toolchain", "target_plan", "operation_plan")), "Wrong benchmark identity")
        for field in ("targets", "operations"):
            counts = row[field]
            require(set(counts) == set(ROLES) and all(type(n) is int and n >= 0 for n in counts.values()),
                    "Invalid benchmark partition counts")
        require(all(row["targets"].values()) and row["operations"]["native"] == 0
                and row["operations"]["allocation"] > 0 and row["operations"]["timing"] > 0
                and row["built"] == row["targets"][role]
                and row["executed"] == row["operations"][role], "Incomplete benchmark partition")
        signature = tuple(row[field] for field in
                          ("toolchain", "target_plan", "targets", "operation_plan", "operations"))
        require(common is None or common == signature, "Inconsistent benchmark worker plans")
        common = signature
        roles.add(role)
    require(roles == set(ROLES), "Missing benchmark role")
    return {"toolchain": common[0], "target_plan": common[1], "targets": common[2],
            "operation_plan": common[3], "operations": common[4]}


def collect(jobs, read_logs, revision):
    expected = {f"Qualification work / MSVC / benchmark-{role}": role for role in ROLES}
    selected = [job for job in jobs if job["name"] in expected]
    require(len(selected) == len(expected) and {j["name"] for j in selected} == set(expected)
            and len({j["id"] for j in selected}) == len(expected), "Missing or duplicate benchmark jobs")
    rows = []
    for job in selected:
        require(job["status"] == "completed" and job["conclusion"] == "success"
                and any(step["name"] == "Configure, build and qualify" and step["conclusion"] == "success"
                        for step in job["steps"]), "Benchmark worker failed or skipped")
        candidates = [line for line in read_logs(job["id"]).splitlines() if RECEIPT in line]
        require(len(candidates) == 1, "Missing or duplicate provider benchmark receipt")
        match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z " + re.escape(RECEIPT) + r"(\{.*\})", candidates[0])
        require(match is not None, "Malformed provider benchmark receipt")
        row = json.loads(match[1])
        require(row["role"] == expected[job["name"]], "Wrong benchmark job role")
        rows.append(row)
    return validate(rows, revision)


def run(role, build, workers):
    revision = os.environ["GITHUB_SHA"]
    require(os.name == "nt" and os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and os.environ.get("UE_QUALIFY_REMOTE") == "ON"
            and SHA.fullmatch(revision) and 1 <= workers <= 4, "Invalid hosted MSVC benchmark context")
    clean_checkout(revision)
    # Independent worktrees; no compiled object or timing-runner handoff.
    toolchain = digest(fingerprint())
    def query(node):
        return subprocess.check_output(["ninja", "-C", str(build), "-t", "query", node], text=True)

    plan = target_plan(query)
    targets = plan["all"]
    groups = partition(targets)
    print("Default build aggregate graph: " + json.dumps(
        {name: children for name, children in plan.items() if name != "all"}, sort_keys=True),
        flush=True)
    print("Default build target plan: " + json.dumps(groups, sort_keys=True), flush=True)
    # All direct inputs of 'all' are compiled across the three workers.
    # Explicit core/app aliases satisfy the existing configured-tree checks
    # even when another role owns these default targets.
    selected = sorted(set(groups[role]) | {"ue_core", "ue_app", "ue_host"})
    subprocess.run(["cmake", "--build", str(build), "--parallel", str(workers),
                    "--target", *selected], check=True)
    leaves = verify_outputs(build, groups[role], plan)
    print(f"Verified physical default build outputs: {leaves}", flush=True)
    # The existing CMake gate checks the complete CTest inventory and exact
    # config. Each actual workload executes sequentially in its own role.
    result = subprocess.run(["cmake", f"-DUE_BUILD_DIR={build}", "-DUE_QUALIFICATION=benchmarks",
                             f"-DUE_CI_BENCHMARK_ROLE={role}", "-DUE_EXPECT_HOST=ON", "-P", "cmake/Qualification.cmake"],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    print(result.stdout, end="", flush=True)
    result.check_returncode()
    operation_plan, operations, executed = execution_receipt(result.stdout, role)
    require(target_plan(query) == plan, "Default build target graph changed during qualification")
    clean_checkout(revision)
    row = {"role": role, "revision": revision, "toolchain": toolchain,
           "target_plan": digest(plan), "targets": {r: len(groups[r]) for r in ROLES},
           "built": len(groups[role]), "operation_plan": operation_plan,
           "operations": operations, "executed": executed}
    print(RECEIPT + json.dumps(row, sort_keys=True))


def verify():
    require(all(os.environ[name] == value for name, value in
                (("IMPACT_RESULT", "success"), ("FULL", "true"), ("WORK_RESULT", "success"))),
            "Benchmark proof requires all full qualification workers")
    repo, run_id, attempt, revision = (os.environ[name] for name in
        ("GITHUB_REPOSITORY", "GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT", "GITHUB_SHA"))
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            and re.fullmatch(r"[1-9][0-9]*", run_id) and re.fullmatch(r"[1-9][0-9]*", attempt),
            "Invalid provider context")
    prefix = f"/repos/{repo}/actions"
    jobs = complete_list(data(f"{prefix}/runs/{run_id}/attempts/{attempt}/jobs?per_page=100"), "jobs")
    result = collect(jobs, lambda jid: logs(f"{prefix}/jobs/{jid}/logs"), revision)
    print("Combined MSVC benchmark proof: " + json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    worker = modes.add_parser("run")
    worker.add_argument("role", choices=ROLES)
    worker.add_argument("build", type=Path)
    worker.add_argument("workers", type=int)
    modes.add_parser("verify")
    args = parser.parse_args()
    if args.mode == "run":
        run(args.role, args.build.resolve(), args.workers)
    else:
        verify()
