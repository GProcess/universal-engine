#!/usr/bin/env python3
"""Collect scoped native static analysis and measured critical-path coverage."""
import argparse
import concurrent.futures
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys
import os

from analysis_shards import RECEIPT, SHARDS, WINDOWS_ONLY_SOURCES, partition, plan_digest
from review_analysis import load_review, reference_controls, review_warnings

ROOT = Path(__file__).resolve().parents[2]

# Direct, in-process suites. Native confinement fixtures are intentionally
# not instrumented by this profile: profile-runtime effects are not part
# of the qualified isolation contract.
COVERAGE_SUITES = (
    "authority", "behavior", "resource", "argument_validation",
    "contract_descriptor", "contract_signature", "contract_conditions",
    "contract_declarations", "contract_compatibility", "contract_view",
    "contribution_binding", "contribution_resolution", "invocation",
    "invocation_endpoint", "invocation_outputs", "resolved_invocation",
    "protected_authority", "effect_bindings", "protected_invocation",
    "protected_resource", "dynamic_foundation", "composition", "sequence",
    "control", "recursive", "execution_lifecycle", "execution_context",
    "completion", "cancellation_temporal", "concurrent_execution",
    "messages", "events", "streams", "flow_control", "execution_interaction",
    "extension_discovery", "extension_dependencies", "boundary_frame",
    "remote_tls", "host", "host_discovery",
)
CRITICAL = (
    "include/ue/authority/AuthorityGrant.hpp",
    "include/ue/invocation/ProtectedInvocation.hpp",
    "include/ue/execution/ExecutionWorker.hpp",
    "include/ue/composition/CompositionDefinition.hpp",
    "include/ue/boundary/Frame.hpp",
    "app/host/Configuration.cpp",
    "app/host/CompositionPlan.cpp",
    "app/host/CompositionSelection.cpp",
    "app/host/CompositionStructure.cpp",
    "app/host/CompositionExecution.cpp",
    "app/host/CompositionSession.cpp",
    "app/host/CompositionNative.cpp",
    "app/host/Environment.cpp",
    "app/host/Discovery.cpp",
    "app/host/Invocation.cpp",
    "app/host/Commands.cpp",
)


def run(args, **kwargs):
    return subprocess.run(args, cwd=ROOT, check=True, **kwargs)


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def tracked_sources():
    paths = run(["git", "ls-files", "-z"], stdout=subprocess.PIPE).stdout.decode().split("\0")
    return {path for path in paths if path.endswith((".cpp", ".c"))}


def analyzer_args(entry):
    args = entry.get("arguments") or shlex.split(entry["command"])
    if Path(args[0]).name not in ("clang-19", "clang++-19"):
        raise ValueError(f"Unexpected analysis compiler: {args[0]}")
    filtered = [args[0]]
    index = 1
    while index < len(args):
        arg = args[index]
        if arg == "-o":
            index += 2
            continue
        if arg != "-c":
            filtered.append(arg)
        index += 1
    return tuple(filtered + ["--analyze", "-Xanalyzer", "-analyzer-output=text", "-o", os.devnull])


def analyze(build, results, shard=None, products_build=None):
    database = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    if products_build is not None:
        extra = json.loads((products_build / "compile_commands.json").read_text(encoding="utf-8"))
        # Preserve every existing compile role and add the actual optional-product roles.
        for entry in extra:
            source = (Path(entry["directory"]) / entry["file"]).resolve()
            if (source.is_relative_to(ROOT / "products")
                    or source == ROOT / "benchmarks/AllocationTracking.cpp"):
                database.append(entry)
    tracked = tracked_sources()
    unique = {}
    configured = set()
    for entry in database:
        directory = Path(entry["directory"]).resolve()
        source = (directory / entry["file"]).resolve()
        if not source.is_relative_to(ROOT):
            continue
        relative = source.relative_to(ROOT).as_posix()
        if relative not in tracked:
            continue
        configured.add(relative)
        args = analyzer_args(entry)
        unique[(str(directory), args)] = relative
    # Analyze applicable standalone roles outside the root CMake graph, too.
    supplemental = {
        "examples/sdk-consumer/Main.cpp": [()],
        "probes/isolation/Main.cpp": [()],
        "tests/HostConfigFuzz.cpp": [()],
        "tests/BoundaryFuzz.cpp": [(), ("-DUE_FUZZ_SEED_GENERATOR=1",)],
    }
    for source, roles in supplemental.items():
        if source not in tracked or source in configured:
            raise ValueError(f"Unexpected supplemental source inventory: {source}")
        configured.add(source)
        for flags in roles:
            args = ("clang++-19", "-std=c++23", "-Wall", "-Wextra", "-Wpedantic",
                    "-I" + str(ROOT / "include"), *flags, str(ROOT / source),
                    "--analyze", "-Xanalyzer", "-analyzer-output=text", "-o", os.devnull)
            unique[(str(ROOT), args)] = source
    if not unique:
        raise ValueError("No project-owned compile commands selected")
    if tracked - configured != WINDOWS_ONLY_SOURCES:
        raise ValueError(f"Unexpected unconfigured source inventory: {sorted(tracked - configured)}")
    reference_controls(results)
    tasks = sorted((directory, args, source) for (directory, args), source in unique.items())
    groups = partition(tasks) if shard is not None else [tasks]
    digest = plan_digest(tasks)
    selected = groups[shard] if shard is not None else tasks

    def inspect(index_task):
        index, (directory, args, source) = index_task
        try:
            result = subprocess.run(args, cwd=directory, capture_output=True,
                                    text=True, errors="replace", timeout=180)
            output = result.stdout + result.stderr
            status = result.returncode
        except subprocess.TimeoutExpired as error:
            output = f"Analyzer timed out: {error}\n"
            status = -1
        warnings = len(re.findall(r"(?m)\bwarning:", output))
        (results / f"analyzer-{index:04}.log").write_text(output, encoding="utf-8")
        return {"source": source, "directory": directory, "arguments": args,
                "returncode": status, "warnings": warnings}

    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as executor:
        records = list(executor.map(inspect, enumerate(selected)))
    report = {"configured_sources": sorted(configured),
              "not_configured": sorted(tracked - configured),
              "commands": records}
    write_json(results / "analysis.json", report)
    compiler = run(["clang++-19", "--version"], text=True, stdout=subprocess.PIPE).stdout.splitlines()[0]
    manifest = load_review()
    if compiler != manifest["compiler"]:
        raise ValueError("Unexpected analyzer compiler identity")
    blobs = {}

    def blob(path):
        if path not in blobs:
            blobs[path] = run(["git", "hash-object", "--", path], text=True,
                              stdout=subprocess.PIPE).stdout.strip()
        return blobs[path]

    review = review_warnings(records, results, ROOT, manifest, compiler, blob)
    write_json(results / "diagnostic-review.json", review)
    failed = len(review["unexpected"])
    print(f"Static analysis: {len(records)} distinct commands; {len(configured)} files; "
          f"{len(review['reviewed'])} reviewed occurrences, {failed} unexpected diagnostics/failures; "
          f"{len(tracked - configured)} unconfigured files")
    if failed:
        raise RuntimeError("Static analysis findings require review")
    if shard is not None:
        receipt = {"revision": run(["git", "rev-parse", "HEAD"], text=True,
                                   stdout=subprocess.PIPE).stdout.strip(),
                   "index": shard, "plan": digest, "counts": list(map(len, groups)),
                   "commands": len(records), "configured": len(configured),
                   "excluded": len(tracked - configured), "compiler": compiler,
                   "reviewed": len(review["reviewed"])}
        if receipt["revision"] != os.environ["GITHUB_SHA"]:
            raise ValueError("Unexpected analyzer checkout")
        write_json(results / "shard-receipt.json", receipt)
        print(RECEIPT + json.dumps(receipt, sort_keys=True))


def coverage(build, results):
    profiles = results / "profiles"
    profiles.mkdir()
    tests = ["ue." + name for name in COVERAGE_SUITES]
    targets = ["ue_" + name + "_tests" for name in COVERAGE_SUITES]
    run(["cmake", "--build", str(build), "--parallel", "2", "--target", *targets])
    expression = "^(" + "|".join(re.escape(test) for test in tests) + ")$"
    inventory = json.loads(run(["ctest", "--test-dir", str(build), "-R", expression,
                                "--show-only=json-v1"], stdout=subprocess.PIPE).stdout)
    actual = sorted(test["name"] for test in inventory["tests"])
    if actual != sorted(tests):
        raise ValueError("Coverage CTest inventory mismatch")
    environment = dict(os.environ, LLVM_PROFILE_FILE=str(profiles / "%p-%m.profraw"))
    run(["ctest", "--test-dir", str(build), "-R", expression,
         "--output-on-failure", "--no-tests=error", "--timeout", "60"], env=environment)
    raw = sorted(str(path) for path in profiles.glob("*.profraw"))
    if not raw:
        raise ValueError("No profile data collected")
    merged = results / "coverage.profdata"
    run(["llvm-profdata-19", "merge", "-sparse", *raw, "-o", str(merged)])
    objects = [build / name for name in targets]
    if not all(path.is_file() for path in objects):
        raise ValueError("Missing coverage object")
    command = ["llvm-cov-19", "export", f"-instr-profile={merged}", str(objects[0])]
    for path in objects[1:]:
        command.extend(["-object", str(path)])
    with (results / "coverage.json").open("wb") as stream:
        run(command, stdout=stream)
    data = json.loads((results / "coverage.json").read_text(encoding="utf-8"))
    files = {}
    for unit in data["data"]:
        for item in unit["files"]:
            path = Path(item["filename"]).resolve()
            if path.is_relative_to(ROOT):
                files[path.relative_to(ROOT).as_posix()] = item["summary"]
    if not files:
        raise ValueError("No project-owned coverage data")
    write_json(results / "coverage-summary.json", {"tests": actual, "files": files})
    for path in CRITICAL:
        summary = files.get(path)
        if not summary or not summary["lines"]["covered"] or not summary["branches"]["covered"]:
            raise ValueError(f"Missing positive coverage control: {path}")
        print(f"{path}: lines {summary['lines']['covered']}/{summary['lines']['count']}; "
              f"branches {summary['branches']['covered']}/{summary['branches']['count']}")
    print(f"Coverage: {len(actual)} suites; {len(files)} project-owned files; "
          f"{len(raw)} raw profiles. No percentage threshold.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("analyze", "coverage"))
    parser.add_argument("build", type=Path)
    parser.add_argument("results", type=Path)
    parser.add_argument("--shard", type=int, choices=range(SHARDS))
    parser.add_argument("--products-build", type=Path)
    args = parser.parse_args()
    if args.mode != "analyze" and (args.shard is not None or args.products_build is not None):
        parser.error("--shard and --products-build are only valid for analyze")
    args.results.mkdir(parents=True, exist_ok=False)
    if args.mode == "analyze":
        analyze(args.build.resolve(), args.results.resolve(), args.shard,
                args.products_build.resolve() if args.products_build else None)
    else:
        coverage(args.build.resolve(), args.results.resolve())


if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError, OSError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
