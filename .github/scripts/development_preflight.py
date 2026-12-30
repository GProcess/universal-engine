#!/usr/bin/env python3
"""Development-only checks. Never grants integration qualification."""
import argparse
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import urllib.parse
import urllib.request

from benchmark_shards import partition, target_plan, verify_outputs

SHA = re.compile(r"[0-9a-f]{40}\Z")
REPOSITORY = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+\Z")
PREFLIGHT_REF = "refs/heads/dev/preflight/"
CACHE_REF = "refs/heads/dev/ci-cache-experiment"
MAX_PR_RESPONSE = 4 * 1024 * 1024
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
# Only the already reviewed checkpoint-specific paths select this narrower
# diagnostic profile. Other host or mixed changes retain broad Linux checks
# and add targeted MSVC host checks.
HOST_INPUTS = {
    "app/host/Checkpoint.cpp",
    "app/host/Checkpoint.hpp",
    "app/host/CheckpointRecord.hpp",
    "tests/HostCheckpointTests.cpp",
    "tests/HostCheckpointTests.cmake",
}
SERVICE_INPUTS = {
    "app/host/Service.cpp",
    "app/host/Service.hpp",
    ".github/scripts/qualify_service_linux.py",
    ".github/scripts/qualify_service_windows.ps1",
}
HOST_TESTS = {
    "ue.host": "ue_host_tests",
    "ue.host_cli": "ue_host",
    "ue.host_checkpoint": "ue_host_checkpoint_tests",
    "ue.host_control": "ue_host_control_tests",
    "ue.bounded_host": "ue_bounded_host_tests",
}
HOST_CONFIGURATION = {
    "CMAKE_BUILD_TYPE": "Release",
    "UE_BUILD_HOST": "ON",
    "UE_BUILD_APP": "ON",
    "UE_BUILD_REMOTE_INTERACTION": "OFF",
    "BUILD_TESTING": "ON",
    "UE_WARNINGS_AS_ERRORS": "ON",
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
    if paths <= HOST_INPUTS:
        return "host"
    return "broad"


def service_diagnostic(rows):
    # This optional privileged trial is deliberately narrower than full CI.
    # Unknown/mixed inputs still widen normal native coverage.
    return any(path in SERVICE_INPUTS for _, _, _, path in rows)


def validate_event(head, event_name, ref, repository, event):
    require(SHA.fullmatch(head) and REPOSITORY.fullmatch(repository)
            and event_name == "push"
            and (ref == CACHE_REF or
                 (ref.startswith(PREFLIGHT_REF) and len(ref) > len(PREFLIGHT_REF))),
            "Unexpected development event or opt-in ref")
    require(isinstance(event, dict) and event.get("ref") == ref
            and event.get("after") == head and event.get("deleted") is False
            and event.get("forced") is False
            and isinstance(event.get("repository"), dict)
            and event["repository"].get("full_name") == repository,
            "Mismatched or unsafe development push")
    return ref.removeprefix("refs/heads/")


def open_integration_requests(repository, branch):
    query = urllib.parse.urlencode({
        "state": "open", "base": "main",
        "head": repository.split("/", 1)[0] + ":" + branch, "per_page": 100,
    })
    request = urllib.request.Request(
        "https://api.github.com/repos/" + repository + "/pulls?" + query,
        headers={"Accept": "application/vnd.github+json",
                 "X-GitHub-Api-Version": "2022-11-28",
                 "User-Agent": "UE-development-preflight"})
    request.add_unredirected_header("Authorization", "Bearer " + os.environ["GH_TOKEN"])
    with urllib.request.urlopen(request, timeout=15) as response:
        url = urllib.parse.urlsplit(response.geturl())
        require(url.scheme == "https" and url.netloc == "api.github.com",
                "Unexpected pull-request provider")
        raw = response.read(MAX_PR_RESPONSE + 1)
    require(len(raw) <= MAX_PR_RESPONSE, "Oversized pull-request response")
    return json.loads(raw)


def integration_request(rows, repository, branch, head):
    require(isinstance(rows, list) and len(rows) <= 1,
            "Ambiguous or invalid integration pull-request inventory")
    if not rows:
        return None
    try:
        row = rows[0]
        require(row["state"] == "open" and type(row["number"]) is int
                and row["number"] > 0 and row["base"]["ref"] == "main"
                and row["base"]["repo"]["full_name"] == repository
                and row["head"]["repo"]["full_name"] == repository
                and row["head"]["ref"] == branch and row["head"]["sha"] == head,
                "Mismatched or stale integration pull request")
        return row["number"]
    except (KeyError, TypeError) as error:
        raise ValueError("Incomplete integration pull request") from error


def plan():
    head = git("rev-parse", "HEAD").decode().strip()
    require(head == os.environ["GITHUB_SHA"], "Unexpected development checkout")
    repository = os.environ["GITHUB_REPOSITORY"]
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    branch = validate_event(head, os.environ["GITHUB_EVENT_NAME"],
                            os.environ["GITHUB_REF"], repository, event)
    pr = integration_request(open_integration_requests(repository, branch),
                             repository, branch, head)
    if pr is not None:
        print("Development plan: " + json.dumps(
            {"head": head, "profile": "integration", "pr": pr}, sort_keys=True))
        print("Ordinary PR qualification owns this exact candidate; no duplicate preflight.")
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            output.write("profile=integration\nservice=false\n")
        return
    bases = git("merge-base", "--all", "refs/remotes/origin/main", head).decode().split()
    require(len(bases) == 1 and SHA.fullmatch(bases[0]), "Missing or ambiguous development base")
    base = bases[0]
    rows = parse_changes(git("diff", "--raw", "--no-renames", "-z", base, head, "--"))
    profile = classify(rows)
    service = service_diagnostic(rows)
    print("Development plan: " + json.dumps(
        {"base": base, "head": head, "profile": profile, "service": service,
         "paths": [r[3] for r in rows]}, sort_keys=True))
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        output.write(f"profile={profile}\nbase={base}\nservice={str(service).lower()}\n")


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


def verify_host_configuration(build):
    values = {}
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([^#/:=]+):[^=]+=(.*)", line)
        if match and match[1] in HOST_CONFIGURATION:
            require(match[1] not in values, f"Duplicate host configuration: {match[1]}")
            values[match[1]] = match[2]
    require(values == HOST_CONFIGURATION, f"Unexpected host development configuration: {values}")


def host(build):
    verify_host_configuration(build)
    build_targets(build, sorted(HOST_TESTS.values()))
    tests(build, HOST_TESTS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    modes.add_parser("plan")
    for mode in ("allocation", "boundary", "host"):
        modes.add_parser(mode).add_argument("build", type=Path)
    args = parser.parse_args()
    if args.mode == "plan":
        plan()
    else:
        {"allocation": allocation, "boundary": boundary, "host": host}[args.mode](args.build.resolve())
