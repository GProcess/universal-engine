#!/usr/bin/env python3
"""Same-run Windows distribution staging and fail-closed consumer handoff."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import urllib.parse
import zipfile

from provider_receipt import complete_list, data, request
from reuse_qualification import logs

ROLES = ("installed", "sdk", "complete")
PROFILES = ("runtime", "sdk", "complete")
META = "share/UniversalEngine/build-info.txt"
RECEIPT = "Windows SDK consumer receipt: "
SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
MAX_BYTES = 128 * 1024 * 1024


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(blob):
    return hashlib.sha256(blob).hexdigest()


def json_bytes(value):
    return (json.dumps(value, sort_keys=True, separators=(",", ":")) + "\n").encode()


def safe_path(name):
    require(not name.startswith("/") and "\\" not in name and ":" not in name
            and "\x00" not in name, "Unsafe ZIP path")
    name = name.removeprefix("./").rstrip("/")
    if not name or name == ".":
        return ""
    for part in name.split("/"):
        require(part not in ("", ".", "..") and not part.endswith((".", " "))
                and not re.fullmatch(r"(?i)(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\..*)?", part),
                "Unsafe ZIP path component")
    return name


def read_zip(blob):
    require(len(blob) <= MAX_BYTES, "Oversized ZIP")
    result, seen, size = {}, set(), 0
    with zipfile.ZipFile(io.BytesIO(blob)) as archive:
        for entry in archive.infolist():
            name = safe_path(entry.filename)
            kind = stat.S_IFMT(entry.external_attr >> 16)
            require(kind in (0, stat.S_IFREG, stat.S_IFDIR)
                    and not entry.flag_bits & 1, "Special or encrypted ZIP member")
            if not name:
                require(entry.is_dir(), "Invalid ZIP root")
                continue
            folded = name.casefold()
            require(folded not in seen, "Duplicate or case-colliding ZIP member")
            seen.add(folded)
            if entry.is_dir():
                require(kind != stat.S_IFREG, "Invalid ZIP directory")
                continue
            require(kind != stat.S_IFDIR, "Invalid ZIP file")
            size += entry.file_size
            require(size <= MAX_BYTES, "Oversized extracted ZIP")
            result[name] = archive.read(entry)
    files = {name.casefold() for name in result}
    for name in files:
        require(not any("/".join(name.split("/")[:i]) in files
                        for i in range(1, len(name.split("/")))), "ZIP file used as directory")
    return result


def read_tree(root):
    require(root.is_dir() and not root.is_symlink(), "Invalid input directory")
    result = {}
    for path in sorted(root.rglob("*")):
        require(not path.is_symlink() and (path.is_dir() or path.is_file()),
                "Unexpected input file type")
        if path.is_file():
            name = path.relative_to(root).as_posix()
            require(safe_path(name) == name, "Unsafe input path")
            result[name] = path.read_bytes()
    require(result and len({name.casefold() for name in result}) == len(result),
            "Empty or ambiguous input directory")
    return result


def write_tree(root, files):
    root.mkdir(parents=True, exist_ok=False)
    for name, blob in sorted(files.items()):
        path = root.joinpath(*PurePosixPath(name).parts)
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as output:
            output.write(blob)


def make_zip(files):
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w", compression=zipfile.ZIP_STORED) as archive:
        for name, blob in sorted(files.items()):
            archive.writestr(name, blob)
    return stream.getvalue()


def metadata(blob, revision):
    rows = blob.decode("utf-8").splitlines()
    result = dict(line.split("=", 1) for line in rows)
    require(len(rows) == len(result) == 14 and all(result.values())
            and result["product"] == "Universal Engine"
            and re.fullmatch(r"\d+\.\d+\.\d+(?:-rc\.[1-9][0-9]*)?", result["version"])
            and result["source_revision"] == revision and result["source_state"] == "clean"
            and result["source_metadata_scope"] == "configure-time snapshot"
            and result["system"] == "Windows" and result["architecture"] == "x64"
            and result["configuration"] == "Release" and result["compiler"] == "MSVC"
            and result["cpp_standard"] == "23" and result["library_type"] == "static"
            and {"system_version", "compiler_version", "cmake_version"} <= set(result),
            "Invalid producer build metadata")
    return result


def archive_name(version, profile):
    require(re.fullmatch(r"\d+\.\d+\.\d+(?:-rc\.[1-9][0-9]*)?", version) and profile in PROFILES,
            "Invalid profile identity")
    return f"universal-engine-{version}-windows-x64-msvc-release-{profile}.zip"


def archive_profiles(files, version, revision):
    expected = {archive_name(version, profile) for profile in PROFILES}
    require(expected | {name + ".sha256" for name in expected} == set(files),
            "Unexpected normal distribution archive inventory")
    profiles = {}
    for profile in PROFILES:
        name = archive_name(version, profile)
        require(files[name + ".sha256"] == f"{digest(files[name])}  {name}\n".encode(),
                "Archive sidecar mismatch")
        profiles[profile] = read_zip(files[name])
        require(metadata(profiles[profile][META], revision)["version"] == version,
                "Archive metadata mismatch")
    for binary in ("bin/universal-engine.exe", "bin/universal-engine-host.exe"):
        require(binary in profiles["runtime"] and binary not in profiles["sdk"],
                "Unexpected executable profile")
    for profile in ("runtime", "sdk"):
        require(all(profiles["complete"].get(name) == value
                    for name, value in profiles[profile].items()), "Profile byte parity mismatch")
    for item in (
            "share/UniversalEngine/capacity/universal-engine-capacity-host.exe",
            "share/UniversalEngine/capacity/ue_capacity_external.exe",
            "share/UniversalEngine/capacity/ue_capacity_native.dll",
            "share/UniversalEngine/examples/host/receipt-plan.json",
            "share/UniversalEngine/examples/host/receipt-request.json"):
        require(item in profiles["complete"] and item not in profiles["runtime"]
                and item not in profiles["sdk"], "Unexpected capacity profile")
    return profiles


def validate_stage(files, revision, run_id, attempt):
    require(SHA.fullmatch(revision) and re.fullmatch(r"[1-9][0-9]*", run_id)
            and re.fullmatch(r"[1-9][0-9]*", attempt), "Invalid same-run identity")
    manifest = json.loads(files["stage.json"])
    require(set(manifest) == {"schema", "revision", "run", "attempt", "version",
                              "toolchain", "members"}
            and manifest["schema"] == 1 and manifest["revision"] == revision
            and manifest["run"] == run_id and manifest["attempt"] == attempt
            and isinstance(manifest["toolchain"], dict) and manifest["toolchain"],
            "Unexpected stage manifest")
    payload = {name: blob for name, blob in files.items() if name != "stage.json"}
    require(manifest["members"] == {name: digest(blob) for name, blob in payload.items()},
            "Stage member digest mismatch")
    original = payload.pop("installed-sdk.zip")
    profiles = archive_profiles(payload, manifest["version"], revision)
    installed = read_zip(original)
    require(installed == profiles["sdk"], "Installed SDK differs from packaged SDK")
    return manifest, payload, {"installed": installed, **profiles}


def command(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def clean_checkout(revision):
    actual = command("git", "rev-parse", "HEAD", text=True, capture_output=True).stdout.strip()
    dirty = command("git", "status", "--porcelain", "--untracked-files=normal",
                    text=True, capture_output=True).stdout
    require(actual == revision and not dirty, "Unexpected or dirty checkout")


def fingerprint():
    # Match the hosted image, selected SDK/toolset, compiler tools and
    # OpenSSL development/runtime bytes. Consumers still compile/run afresh.
    names = ("ImageOS", "ImageVersion", "VCToolsVersion", "WindowsSDKVersion",
             "VSCMD_ARG_TGT_ARCH", "VSCMD_ARG_HOST_ARCH", "INCLUDE", "LIB")
    result = {name: os.environ.get(name) for name in names}
    require(all(result.values()), "Missing Windows toolchain identity")
    for name in ("cl.exe", "link.exe", "lib.exe", "cmake.exe", "ninja.exe"):
        location = shutil.which(name)
        require(location is not None, "Missing Windows compiler/build tool")
        result[name] = digest(Path(location).read_bytes())
    cl = Path(shutil.which("cl.exe")).parent
    for name in ("c1.dll", "c1xx.dll", "c2.dll"):
        result[name] = digest((cl / name).read_bytes())
    openssl = Path(os.environ["OPENSSL_ROOT_DIR"])
    dependencies = {}
    for name in ("include", "lib"):
        for path, blob in read_tree(openssl / name).items():
            dependencies[f"{name}/{path}"] = digest(blob)
    dlls = sorted((openssl / "bin").glob("lib*-3*.dll"))
    require(any(p.name.startswith("libssl-") for p in dlls)
            and any(p.name.startswith("libcrypto-") for p in dlls), "Missing OpenSSL runtime")
    for path in dlls:
        require(path.is_file() and not path.is_symlink(), "Invalid OpenSSL DLL")
        dependencies["bin/" + path.name] = digest(path.read_bytes())
    result["openssl"] = digest(json_bytes(dependencies))
    return result


def context():
    revision, run, attempt = (os.environ[name] for name in
                             ("GITHUB_SHA", "GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT"))
    require(os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and os.environ.get("UE_QUALIFY_REMOTE") == "ON", "Invalid hosted distribution context")
    return revision, run, attempt


def prepare(build, destination):
    revision, run, attempt = context()
    clean_checkout(revision)
    build_info = (build / "ue-build-info/Release/build-info.txt").read_bytes()
    version = metadata(build_info, revision)["version"]
    payload = read_tree(build / "ue-distribution-staged/Release")
    archive_profiles(payload, version, revision)
    original = build / "ue-ci-original-installation"
    require(not original.exists(), "Installed SDK staging prefix already exists")
    env = dict(os.environ, CMAKE_INSTALL_MODE="COPY")
    env.pop("DESTDIR", None)
    for component in ("Common", "SDK"):
        command("cmake", "--install", str(build), "--config", "Release", "--prefix",
                str(original), "--component", component, env=env)
    payload["installed-sdk.zip"] = make_zip(read_tree(original))
    manifest = {"schema": 1, "revision": revision, "run": run, "attempt": attempt,
                "version": version, "toolchain": fingerprint(),
                "members": {name: digest(blob) for name, blob in payload.items()}}
    payload["stage.json"] = json_bytes(manifest)
    validate_stage(payload, revision, run, attempt)
    clean_checkout(revision)
    write_tree(destination, payload)
    print("Windows distribution producer staged only; NOT QUALIFIED")


def retrieve(artifact_id, expected_digest):
    revision, run, attempt = context()
    repo = os.environ["GITHUB_REPOSITORY"]
    expected_digest = expected_digest.removeprefix("sha256:")
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            and re.fullmatch(r"[1-9][0-9]*", artifact_id)
            and DIGEST.fullmatch(expected_digest), "Invalid staged artifact reference")
    prefix = f"/repos/{repo}/actions"
    rows = complete_list(data(f"{prefix}/runs/{run}/artifacts?per_page=100"), "artifacts")
    selected = [a for a in rows if a["name"] == f"windows-distribution-stage-{attempt}"]
    require(len(selected) == 1 and selected[0]["id"] == int(artifact_id)
            and selected[0]["expired"] is False
            and selected[0]["digest"] == "sha256:" + expected_digest,
            "Missing, expired, wrong-run or wrong-digest stage")
    with request(f"{prefix}/artifacts/{artifact_id}/zip") as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https",
                "Non-HTTPS provider storage")
        blob = response.read(MAX_BYTES + 1)
    require(len(blob) <= MAX_BYTES and digest(blob) == expected_digest,
            "Staged artifact provider hash mismatch")
    manifest, payload, roles = validate_stage(read_zip(blob), revision, run, attempt)
    return manifest, payload, roles, expected_digest


def receipt(role, artifact_id, expected_digest, manifest):
    return {"role": role, "artifact": int(artifact_id), "sha256": expected_digest,
            "revision": manifest["revision"], "manifest": digest(json_bytes(manifest))}


def consume(role, artifact_id, expected_digest, destination):
    manifest, _, roles, expected_digest = retrieve(artifact_id, expected_digest)
    require(fingerprint() == manifest["toolchain"], "Consumer toolchain identity differs")
    # Read-only provider token is not needed by any consumer executable.
    os.environ.pop("GH_TOKEN", None)
    clean_checkout(manifest["revision"])
    write_tree(destination / "original-installation", roles[role])
    test_root = destination / "consumer"
    test_root.mkdir()
    args = ["cmake", f"-DUE_BUILD_DIR={test_root}", "-DUE_CONFIG=Release",
            "-DUE_COMPILER=cl", f"-DUE_EXPECTED_VERSION={manifest['version']}",
            "-DUE_PACKAGE_INSTALL_DIR=lib/cmake/UniversalEngine",
            "-DUE_DATA_INSTALL_DIR=share/UniversalEngine", "-DUE_EXECUTABLE_SUFFIX=.exe",
            "-DUE_CI_HANDOFF=ON"]
    prefix = destination / "original-installation"
    if role == "installed":
        args += [f"-DUE_CI_INSTALLED_PREFIX={prefix}"]
    else:
        args += [f"-DUE_SDK_PREFIX={prefix}", f"-DUE_SDK_PROFILE={role}"]
    command(*args, "-P", "tests/SdkTests.cmake")
    clean_checkout(manifest["revision"])
    print(RECEIPT + json.dumps(receipt(role, artifact_id, expected_digest, manifest), sort_keys=True))


def require_consumers(jobs, read_logs, artifact_id, expected_digest, manifest):
    names = {f"Distribution work / Windows / MSVC / {role}": role for role in ROLES}
    selected = [job for job in jobs if job["name"] in names]
    require(len(selected) == len(names) and {job["name"] for job in selected} == set(names)
            and len({job["id"] for job in selected}) == len(names),
            "Missing or duplicate SDK consumer jobs")
    for job in selected:
        role = names[job["name"]]
        require(job["status"] == "completed" and job["conclusion"] == "success"
                and any(step["name"] == "Qualify staged SDK" and step["conclusion"] == "success"
                        for step in job["steps"]), "SDK consumer failed or skipped")
        rows = [line for line in read_logs(job["id"]).splitlines() if RECEIPT in line]
        require(len(rows) == 1, "Missing or duplicate SDK consumer receipt")
        match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z " + re.escape(RECEIPT) + r"(\{.*\})", rows[0])
        require(match is not None and json.loads(match[1]) ==
                receipt(role, artifact_id, expected_digest, manifest), "Wrong SDK consumer receipt")


def finalize(artifact_id, expected_digest, destination):
    require(all(os.environ[name] == "success" for name in
                ("IMPACT_RESULT", "PRODUCER_RESULT", "CONSUMERS_RESULT")),
            "Windows distribution cannot qualify without producer and all consumers")
    revision, run, attempt = context()
    manifest, payload, _, expected_digest = retrieve(artifact_id, expected_digest)
    prefix = f"/repos/{os.environ['GITHUB_REPOSITORY']}/actions"
    jobs = complete_list(data(f"{prefix}/runs/{run}/attempts/{attempt}/jobs?per_page=100"), "jobs")
    require_consumers(jobs, lambda jid: logs(f"{prefix}/jobs/{jid}/logs"),
                      artifact_id, expected_digest, manifest)
    clean_checkout(revision)
    write_tree(destination, payload)
    print("Windows distribution qualification: all three SDK roles passed on the same staged bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    stage = modes.add_parser("prepare")
    stage.add_argument("build", type=Path)
    stage.add_argument("destination", type=Path)
    for mode in ("consume", "finalize"):
        sub = modes.add_parser(mode)
        if mode == "consume":
            sub.add_argument("role", choices=ROLES)
        sub.add_argument("artifact_id")
        sub.add_argument("digest")
        sub.add_argument("destination", type=Path)
    args = parser.parse_args()
    if args.mode == "prepare":
        prepare(args.build.resolve(), args.destination.resolve())
    elif args.mode == "consume":
        consume(args.role, args.artifact_id, args.digest, args.destination.resolve())
    else:
        finalize(args.artifact_id, args.digest, args.destination.resolve())


if __name__ == "__main__":
    main()
