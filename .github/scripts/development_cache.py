#!/usr/bin/env python3
"""Development-only cold/warm GCC cache experiment; no integration proof."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import urllib.parse

from cache_probe import CONFIG, probe
from development_preflight import tests
from provider_receipt import complete_list, data, request
from windows_distribution import digest, json_bytes, make_zip, read_zip, require, write_tree

REF = "refs/heads/dev/ci-cache-experiment"
WORKFLOW = ".github/workflows/development-preflight.yml"
JOB = "Development / GCC cache experiment"
ARTIFACT = "development-gcc-cache-1"
SCHEMA = 1
LIMIT = 64 * 1024 * 1024
# ccache 4.9.1 LocalStorage uses 2-4 hexadecimal directory levels.
# Its 160-bit digest has 4 hexadecimal digits followed by 29 base32hex
# digits (unpadded), then the result-entry suffix R. See upstream
# src/util/string.cpp::format_digest and src/storage/local/LocalStorage.cpp.
ENTRY = re.compile(r"(?:[0-9a-f]/){2}(?:[0-9a-f]/){0,2}[0-9a-v]+R\Z")
RESULT_KEY = re.compile(r"[0-9a-f]{4}[0-9a-v]{29}R\Z")


def result_path(name):
    return ENTRY.fullmatch(name) is not None and RESULT_KEY.fullmatch(
        name.replace("/", "")) is not None
SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
POLICY = (WORKFLOW, ".github/scripts/development_cache.py",
          ".github/scripts/cache_probe.py", ".github/scripts/windows_distribution.py",
          ".github/scripts/provider_receipt.py")
TARGETS = ("ue_bounded_data_tests", "ue_bounded_data_allocation_tests")
TESTS = {"ue.bounded_data", "ue.bounded_data_allocation"}
CONFIGURATION = ("-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                 "-DCMAKE_CXX_COMPILER=g++-14", "-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF",
                 "-DUE_BUILD_APP=ON", "-DBUILD_TESTING=ON", "-DUE_BUILD_BENCHMARKS=ON",
                 "-DUE_WARNINGS_AS_ERRORS=ON", "-DUE_BUILD_HOST=OFF",
                 "-DUE_BUILD_REMOTE_INTERACTION=OFF")


def command(*args, **kwargs):
    return subprocess.check_output(args, text=True, **kwargs).strip()


def git(*args):
    return command("git", *args)


def cache_files(root):
    require(root.is_dir() and not root.is_symlink(), "Invalid cache root")
    files = {}
    total = 0
    for path in sorted(root.rglob("*")):
        require(not path.is_symlink() and (path.is_dir() or path.is_file()),
                "Unexpected cache file type")
        name = path.relative_to(root).as_posix()
        if path.is_file() and result_path(name):
            size = path.stat().st_size
            total += size
            require(0 < size and total <= LIMIT, "Invalid cache result size")
            files[name] = path.read_bytes()
    require(files, "No compiler result entries")
    return files


def manifest(identity, files):
    return {"schema": SCHEMA, **identity,
            "files": {name: digest(blob) for name, blob in sorted(files.items())}}


def encode(identity, files):
    require(files and sum(map(len, files.values())) <= LIMIT
            and all(result_path(name) and blob for name, blob in files.items()),
            "Invalid result inventory")
    return make_zip({"receipt.json": json_bytes(manifest(identity, files)), **files})


def decode(blob, expected):
    require(len(blob) <= LIMIT, "Oversized cache payload")
    payload = read_zip(blob)
    require("receipt.json" in payload, "Missing cache manifest")
    receipt = json.loads(payload.pop("receipt.json"))
    require(payload and sum(map(len, payload.values())) <= LIMIT
            and all(result_path(name) and value for name, value in payload.items()),
            "Invalid cache result inventory")
    require(receipt == manifest(expected, payload), "Cache provenance or file hash mismatch")
    return payload


def decode_provider(blob, expected_digest, expected):
    require(DIGEST.fullmatch(expected_digest) and digest(blob) == expected_digest,
            "Cache provider ZIP digest mismatch")
    outer = read_zip(blob)
    require(set(outer) == {"cache.zip"}, "Unexpected provider ZIP inventory")
    return decode(outer["cache.zip"], expected)


def identity():
    repo = os.environ["GITHUB_REPOSITORY"]
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())
    revision = git("rev-parse", "HEAD")
    repo_id = int(os.environ["GITHUB_REPOSITORY_ID"])
    run = int(os.environ["GITHUB_RUN_ID"])
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            and os.environ["GITHUB_EVENT_NAME"] == "push"
            and os.environ["GITHUB_REF"] == event["ref"] == REF
            and os.environ["GITHUB_RUN_ATTEMPT"] == "1"
            and os.environ["RUNNER_ENVIRONMENT"] == "github-hosted"
            and not event["forced"] and event["repository"]["id"] == repo_id
            and event["after"] == revision == os.environ["GITHUB_SHA"]
            and SHA.fullmatch(revision) and SHA.fullmatch(event["before"])
            and run > 0 and repo_id > 0,
            "Cache experiment requires exact first-attempt same-repository branch push")
    parent = event["before"]
    if parent != "0" * 40:
        require(git("rev-parse", "HEAD^") == parent, "Nonlinear experiment push")
    return repo, {"repo_id": repo_id, "ref": REF, "revision": revision,
                  "run": run, "attempt": 1}, parent


def tool_identity():
    compiler = Path(shutil.which("g++-14")).resolve()
    tools = [compiler]
    for name in ("cc1plus", "as", "ld", "collect2"):
        location = command(str(compiler), f"-print-prog-name={name}")
        tool = Path(shutil.which(location) or location).resolve()
        require(tool.is_file(), f"Missing compiler tool: {name}")
        tools.append(tool)
    for name in ("ccache", "cmake", "ninja", "ar", "ranlib"):
        tools.append(Path(shutil.which(name)).resolve())
    # Explicit conservative environment identity; preprocessed cache keys also
    # cover actual header bytes and flags. No relaxed compiler check or direct mode.
    record = {"tools": {str(p): digest(p.read_bytes()) for p in tools},
              "gcc": command(str(compiler), "-dumpfullversion"),
              "search": command(str(compiler), "-print-search-dirs"),
              "system": Path("/etc/os-release").read_text(),
              "architecture": command("uname", "-m"),
              "configuration": list(CONFIGURATION), "targets": list(TARGETS),
              "cache_config": CONFIG.replace("max_size = 512M", "max_size = 64M"),
              "build_root": str(Path(os.environ["RUNNER_TEMP"]).resolve() / "ue-development-cache"),
              "policy": {
                  path: git("rev-parse", "HEAD:" + path) for path in POLICY}}
    return digest(json_bytes(record))


def restore(repo, current, parent):
    if parent == "0" * 40:
        return None, "new branch"
    if subprocess.run(["git", "diff", "--quiet", parent, "HEAD", "--", *POLICY]).returncode != 0:
        return None, "cache policy changed"
    prefix = f"/repos/{repo}/actions"
    query = urllib.parse.urlencode({"head_sha": parent, "event": "push", "per_page": 100})
    rows = complete_list(data(f"{prefix}/runs?{query}"), "workflow_runs")
    selected = [r for r in rows if r["path"] == WORKFLOW
                and r["head_branch"] == REF.removeprefix("refs/heads/")
                and r["head_sha"] == parent and r["event"] == "push"
                and r["repository"]["id"] == current["repo_id"]
                and r["head_repository"]["id"] == current["repo_id"]]
    require(len(selected) <= 1, "Ambiguous cache provider run")
    if not selected:
        return None, "no previous experiment"
    run = selected[0]
    if run["status"] != "completed" or run["conclusion"] != "success":
        return None, "previous experiment not successful"
    require(run["run_attempt"] == 1 and type(run["id"]) is int
            and 0 < run["id"] != current["run"], "Wrong cache provider attempt")
    jobs = complete_list(data(f"{prefix}/runs/{run['id']}/attempts/1/jobs?per_page=100"), "jobs")
    selected = [j for j in jobs if j["name"] == JOB]
    require(len(selected) == 1 and selected[0]["status"] == "completed"
            and selected[0]["conclusion"] == "success"
            and {"Compare independent cold and cached builds", "Preserve verified development cache"}
            <= {s["name"] for s in selected[0]["steps"]
                if s["status"] == "completed" and s["conclusion"] == "success"},
            "Missing successful cache producer evidence")
    artifacts = complete_list(data(f"{prefix}/runs/{run['id']}/artifacts?per_page=100"),
                              "artifacts")
    selected = [a for a in artifacts if a["name"] == ARTIFACT]
    require(len(selected) == 1 and selected[0]["expired"] is False
            and type(selected[0]["id"]) is int and selected[0]["id"] > 0
            and re.fullmatch(r"sha256:[0-9a-f]{64}", selected[0]["digest"]),
            "Missing, expired or ambiguous cache artifact")
    artifact = selected[0]
    with request(f"{prefix}/artifacts/{artifact['id']}/zip") as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https",
                "Non-HTTPS cache storage")
        blob = response.read(LIMIT + 1024 * 1024)
    require(len(blob) <= LIMIT + 65536, "Oversized cache provider")
    expected = current | {"run": run["id"], "revision": parent}
    # Tool identity mismatch is not a cache hit. Do not silently restore it.
    files = decode_provider(blob, artifact["digest"].removeprefix("sha256:"), expected)
    print("Development cache import: " + json.dumps(
        {"provider_run": run["id"], "artifact": artifact["id"],
         "revision": parent, "digest": artifact["digest"], "files": len(files)}, sort_keys=True))
    return files, "previous exact branch push"


def cache_environment(root):
    require(root.is_dir() and not any(root.iterdir()), "Cache workspace must be fresh")
    config = root / "ccache.conf"
    config.write_text(CONFIG.replace("max_size = 512M", "max_size = 64M"), encoding="utf-8")
    return clean_environment() | {"CCACHE_DIR": str(root / "cache"),
                                  "CCACHE_CONFIGPATH": str(config)}


def clean_environment():
    return {k: v for k, v in os.environ.items() if not k.upper().startswith("CCACHE_")}


def poison_control(tool):
    with tempfile.TemporaryDirectory(prefix="ue-cache-poison-") as name:
        work = Path(name)
        env = cache_environment(work)
        source = work / "probe.cpp"
        source.write_text("int answer() { return 73; }\n")
        obj = work / "probe.o"
        def compile_once():
            obj.unlink(missing_ok=True)
            command(tool, "g++-14", "-O2", "-c", str(source), "-o", str(obj),
                    cwd=work, env=env)
            return digest(obj.read_bytes())
        expected = compile_once()
        require(compile_once() == expected, "Warm control mismatch")
        entries = cache_files(work / "cache")
        require(len(entries) == 1, "Ambiguous poisoned result control")
        result = work / "cache" / next(iter(entries))
        result.write_bytes(b"corrupted compiler cache result")
        command(tool, "--zero-stats", env=env)
        require(compile_once() == expected, "Corrupted cache changed compiler output")
        stats = command(tool, "--print-stats", env=env)
        require(preprocessed_hits(stats) == 0, "Corrupt cache was treated as a hit")
        print("Corrupted cache result rejected and independently recompiled.")


def preprocessed_hits(stats):
    rows = [int(parts[1]) for line in stats.splitlines()
            if len(parts := line.split()) == 2 and "hit" in parts[0]
            and "preprocess" in parts[0] and parts[1].isdigit()]
    require(rows, "Missing preprocessed cache statistics")
    return sum(rows)


def build(directory, environment, tool=None):
    if directory.exists():
        require(directory.is_dir() and not directory.is_symlink(), "Invalid build directory")
        shutil.rmtree(directory)
    options = ["-DCMAKE_CXX_COMPILER_LAUNCHER=" + tool] if tool else []
    subprocess.run(["cmake", "-S", ".", "-B", str(directory), *CONFIGURATION, *options],
                   env=environment, check=True)
    start = time.monotonic()
    subprocess.run(["cmake", "--build", str(directory), "--parallel", "3",
                    "--target", *TARGETS], env=environment, check=True)
    seconds = time.monotonic() - start
    objects = {p.relative_to(directory).as_posix(): digest(p.read_bytes())
               for p in directory.rglob("*.o") if p.is_file()}
    require(objects, "Missing real compiler objects")
    for target in TARGETS:
        path = directory / target
        require(path.is_file() and not path.is_symlink(), "Missing target output")
        objects[target] = digest(path.read_bytes())
    return seconds, objects


def run(stage):
    repo, current, parent = identity()
    current["tool_identity"] = tool_identity()
    imported, reason = restore(repo, current, parent)
    # The read-only token is needed only for provider metadata and bytes.
    os.environ.pop("GH_TOKEN", None)
    os.environ.pop("GITHUB_TOKEN", None)
    control = probe("g++-14")
    require(control["status"] == "verified-local-probe", "Fresh cache control refused")
    print("Development cache controls: " + json.dumps(control, sort_keys=True))
    tool = str(Path(shutil.which("ccache")).resolve())
    poison_control(tool)
    # Fresh exclusive directory on a disposable runner. A stable absolute
    # build path across runs permits conservative hash_dir=true reuse.
    work = Path(os.environ["RUNNER_TEMP"]).resolve() / "ue-development-cache"
    work.mkdir(exist_ok=False)
    try:
        directory = work / "build"
        root = work / "cache-work"
        root.mkdir()
        env = cache_environment(root)
        if imported is not None:
            write_tree(root / "cache", imported)
        cold, direct = build(directory, clean_environment())
        tests(directory, TESTS)
        command(tool, "--zero-stats", env=env)
        first, cached = build(directory, env, tool)
        require(direct == cached, "Cached objects differ from independent direct build")
        first_hits = preprocessed_hits(command(tool, "--print-stats", env=env))
        tests(directory, TESTS)
        command(tool, "--zero-stats", env=env)
        warm, cached = build(directory, env, tool)
        require(direct == cached, "Warm objects differ from independent direct build")
        hits = preprocessed_hits(command(tool, "--print-stats", env=env))
        require(hits > 0, "No real warm preprocessed hits")
        if imported is not None:
            require(first_hits > 0, "Restored cache produced no verified cross-run hits")
        tests(directory, TESTS)
        files = cache_files(root / "cache")
        stage.mkdir(parents=True, exist_ok=False)
        blob = encode(current, files)
        require(len(blob) <= LIMIT, "Oversized cache ZIP")
        (stage / "cache.zip").write_bytes(blob)
        print("Development cache experiment receipt: " + json.dumps(
            {**current, "imported": imported is not None, "reason": reason,
             "cold_seconds": round(cold, 3), "first_cached_seconds": round(first, 3),
             "warm_seconds": round(warm, 3), "first_hits": first_hits, "warm_hits": hits,
             "identical_objects_and_executables": len(direct), "cache_files": len(files),
             "cache_sha256": digest(blob), "qualification": False}, sort_keys=True))
    finally:
        shutil.rmtree(work)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    run(parser.parse_args().stage)
