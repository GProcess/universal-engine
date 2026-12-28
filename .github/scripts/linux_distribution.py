#!/usr/bin/env python3
"""Same-run Linux SDK handoff, preserving original TAR bytes and file modes."""
import argparse
import io
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import tarfile
import urllib.parse

from provider_receipt import complete_list, data, request
from reuse_qualification import logs
from windows_distribution import (DIGEST, MAX_BYTES, META, PROFILES, ROLES, SHA,
    clean_checkout, command, context, digest, json_bytes, read_tree, read_zip,
    require, safe_path, write_tree)

COMPILERS = {"gcc": ("GCC", "GNU", "g++-14"), "clang": ("Clang", "Clang", "clang++-19")}
RECEIPT = "Linux SDK consumer receipt: "


def mode_for(name):
    return 0o755 if name in ("bin/universal-engine", "bin/universal-engine-host",
                             "share/UniversalEngine/capacity/universal-engine-capacity-host",
                             "share/UniversalEngine/capacity/ue_capacity_external") else 0o644


def read_tar(blob):
    require(len(blob) <= MAX_BYTES, "Oversized TAR")
    result, seen, size = {}, set(), 0
    with tarfile.open(fileobj=io.BytesIO(blob), mode="r:gz") as archive:
        for entry in archive:
            require(entry.isfile() or entry.isdir(), "Special TAR member")
            require(not entry.issparse(), "Sparse TAR member")
            name = safe_path(entry.name)
            require(not any(ord(c) < 32 for c in name), "Control in TAR path")
            if not name:
                require(entry.isdir() and entry.mode == 0o755, "Invalid TAR root")
                continue
            folded = name.casefold()
            require(folded not in seen and len(seen) < 10000, "Duplicate or oversized TAR inventory")
            seen.add(folded)
            if entry.isdir():
                require(entry.mode == 0o755, "Unexpected TAR directory mode")
                continue
            require(entry.mode == mode_for(name), "Unexpected TAR file mode")
            size += entry.size
            require(size <= MAX_BYTES, "Oversized extracted TAR")
            stream = archive.extractfile(entry)
            require(stream is not None, "Missing TAR member")
            with stream:
                value = stream.read()
            require(len(value) == entry.size, "Truncated TAR member")
            result[name] = (value, entry.mode)
    files = {name.casefold() for name in result}
    for name in seen:
        require(not any("/".join(name.split("/")[:i]) in files
                        for i in range(1, len(name.split("/")))), "TAR file used as directory")
    return result


def pack_installed(root):
    files = read_tree(root)
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w:gz", format=tarfile.GNU_FORMAT) as archive:
        for name, blob in sorted(files.items()):
            mode = stat.S_IMODE((root / name).stat().st_mode)
            require(mode == mode_for(name), "Unexpected installed SDK mode")
            entry = tarfile.TarInfo(name)
            entry.mode, entry.size = mode, len(blob)
            archive.addfile(entry, io.BytesIO(blob))
    return stream.getvalue()


def extract_verified(root, files):
    write_tree(root, {name: blob for name, (blob, _) in files.items()})
    for name, (_, mode) in files.items():
        path = root / name
        path.chmod(mode)
        require(stat.S_IMODE(path.stat().st_mode) == mode, "Failed to preserve TAR mode")


def metadata(blob, revision, toolchain):
    rows = blob.decode("utf-8").splitlines()
    result = dict(line.split("=", 1) for line in rows)
    require(len(rows) == len(result) == 14 and all(result.values())
            and result["product"] == "Universal Engine"
            and re.fullmatch(r"\d+\.\d+\.\d+(?:-rc\.[1-9][0-9]*)?", result["version"])
            and result["source_revision"] == revision and result["source_state"] == "clean"
            and result["source_metadata_scope"] == "configure-time snapshot"
            and result["system"] == "Linux" and result["architecture"] == "x64"
            and result["configuration"] == "Release" and result["compiler"] == COMPILERS[toolchain][1]
            and result["cpp_standard"] == "23" and result["library_type"] == "static"
            and {"system_version", "compiler_version", "cmake_version"} <= set(result),
            "Invalid Linux producer metadata")
    return result


def archive_name(version, toolchain, profile):
    require(re.fullmatch(r"\d+\.\d+\.\d+(?:-rc\.[1-9][0-9]*)?", version)
            and toolchain in COMPILERS and profile in PROFILES, "Invalid profile")
    return f"universal-engine-{version}-linux-x64-{toolchain}-release-{profile}.tar.gz"


def archive_profiles(files, version, revision, toolchain):
    expected = {archive_name(version, toolchain, role) for role in PROFILES}
    require(set(files) == expected | {name + ".sha256" for name in expected}, "Wrong archive inventory")
    profiles = {}
    for role in PROFILES:
        name = archive_name(version, toolchain, role)
        require(files[name + ".sha256"] == f"{digest(files[name])}  {name}\n".encode(), "Sidecar mismatch")
        profile = read_tar(files[name])
        require(metadata(profile[META][0], revision, toolchain)["version"] == version, "Version mismatch")
        profiles[role] = profile
    for binary in ("bin/universal-engine", "bin/universal-engine-host"):
        require(binary in profiles["runtime"] and binary not in profiles["sdk"],
                "Unexpected executable profile")
    for role in ("runtime", "sdk"):
        require(all(profiles["complete"].get(name) == value for name, value in profiles[role].items()),
                "Profile byte/mode parity mismatch")
    for item in (
            "share/UniversalEngine/capacity/universal-engine-capacity-host",
            "share/UniversalEngine/capacity/ue_capacity_external",
            "share/UniversalEngine/capacity/libue_capacity_native.so",
            "share/UniversalEngine/examples/host/receipt-plan.json",
            "share/UniversalEngine/examples/host/receipt-request.json"):
        require(item in profiles["complete"] and item not in profiles["runtime"]
                and item not in profiles["sdk"], "Unexpected capacity profile")
    return profiles


def validate_stage(files, revision, run, attempt, toolchain):
    require(SHA.fullmatch(revision) and re.fullmatch(r"[1-9][0-9]*", run)
            and re.fullmatch(r"[1-9][0-9]*", attempt), "Invalid same-run identity")
    manifest = json.loads(files["stage.json"])
    require(set(manifest) == {"schema", "revision", "run", "attempt", "version", "compiler", "toolchain", "members"}
            and manifest["schema"] == 1 and manifest["revision"] == revision
            and manifest["run"] == run and manifest["attempt"] == attempt
            and manifest["compiler"] == toolchain and isinstance(manifest["toolchain"], dict)
            and manifest["toolchain"], "Wrong Linux stage identity")
    payload = {name: blob for name, blob in files.items() if name != "stage.json"}
    require(manifest["members"] == {name: digest(blob) for name, blob in payload.items()}, "Stage member digest mismatch")
    original = payload.pop("installed-sdk.tar.gz")
    profiles = archive_profiles(payload, manifest["version"], revision, toolchain)
    installed = read_tar(original)
    require(installed == profiles["sdk"], "Installed SDK differs in bytes or modes")
    return manifest, payload, {"installed": installed, **profiles}


def header_digest(directory):
    # System development packages may expose headers via symlinks. Hash their
    # actual bytes, unlike untrusted distribution archives, which reject links.
    directory = directory.resolve(strict=True)
    require(directory.is_dir(), "Missing development headers")
    files = {}
    for path in sorted(directory.rglob("*")):
        if path.is_dir():
            require(not path.is_symlink(), "Unexpected linked header directory")
            continue
        require(path.is_file(), "Missing or special development header")
        files[path.relative_to(directory).as_posix()] = digest(path.read_bytes())
    require(files, "Empty development header inventory")
    return digest(json_bytes(files))


def fingerprint(toolchain):
    require(os.name == "posix" and os.uname().sysname == "Linux"
            and os.uname().machine == "x86_64" and os.getuid() != 0, "Invalid Linux host")
    compiler = COMPILERS[toolchain][2]
    result = {name: os.environ.get(name) for name in ("ImageOS", "ImageVersion")}
    require(all(result.values()), "Missing image identity")
    def capture(*args):
        return subprocess.check_output(args, text=True).strip()
    for name in (compiler, "cmake", "ninja", "ld", "ar", "as", "pkg-config"):
        path = shutil.which(name)
        require(path is not None, "Missing tool " + name)
        result[name] = digest(Path(path).read_bytes())
    result["compiler_version"] = capture(compiler, "--version")
    result["compiler_search"] = capture(compiler, "-print-search-dirs")
    for name in ("libstdc++.so", "libgcc_s.so.1"):
        path = Path(capture(compiler, "-print-file-name=" + name))
        require(path.is_file(), "Missing compiler runtime " + name)
        result[name] = digest(path.read_bytes())
    if toolchain == "gcc":
        for name in ("cc1plus", "collect2"):
            path = Path(capture(compiler, "-print-prog-name=" + name))
            require(path.is_file(), "Missing GCC internal tool")
            result[name] = digest(path.read_bytes())
    else:
        directory = Path(capture(compiler, "-print-resource-dir"))
        result["clang_resource_headers"] = header_digest(directory / "include")
    result["openssl_version"] = capture("pkg-config", "--modversion", "openssl")
    lib = Path(capture("pkg-config", "--variable=libdir", "openssl"))
    for name in ("libssl.so", "libcrypto.so"):
        result[name] = digest((lib / name).read_bytes())
    result["openssl_headers"] = header_digest(Path("/usr/include/openssl"))
    # Include multiarch configuration and the installed development package versions.
    config = Path("/usr/include/x86_64-linux-gnu/openssl")
    result["openssl_config"] = header_digest(config)
    result["standard_cpp_headers"] = header_digest(Path("/usr/include/c++/14"))
    result["standard_cpp_config"] = header_digest(Path("/usr/include/x86_64-linux-gnu/c++/14"))
    result["packages"] = capture("dpkg-query", "-W", "-f=${Package}=${Version}\n",
        "libssl-dev", "libc6", "libc6-dev", "libstdc++6", "libstdc++-14-dev", "gcc-14", "g++-14", "binutils")
    return result


def prepare(toolchain, build, destination):
    revision, run, attempt = context()
    clean_checkout(revision)
    version = metadata((build / "ue-build-info/Release/build-info.txt").read_bytes(),
                       revision, toolchain)["version"]
    payload = read_tree(build / "ue-distribution-staged/Release")
    archive_profiles(payload, version, revision, toolchain)
    original = build / "ue-ci-original-installation"
    require(not original.exists(), "Installed SDK staging prefix exists")
    env = dict(os.environ, CMAKE_INSTALL_MODE="COPY")
    env.pop("DESTDIR", None)
    for component in ("Common", "SDK"):
        command("cmake", "--install", str(build), "--config", "Release", "--prefix",
                str(original), "--component", component, env=env)
    payload["installed-sdk.tar.gz"] = pack_installed(original)
    manifest = {"schema": 1, "revision": revision, "run": run, "attempt": attempt,
                "version": version, "compiler": toolchain, "toolchain": fingerprint(toolchain),
                "members": {name: digest(blob) for name, blob in payload.items()}}
    payload["stage.json"] = json_bytes(manifest)
    validate_stage(payload, revision, run, attempt, toolchain)
    clean_checkout(revision)
    write_tree(destination, payload)
    print("Linux distribution producer staged only; NOT QUALIFIED")


def retrieve(toolchain, artifact_id, expected_digest):
    revision, run, attempt = context()
    repo = os.environ["GITHUB_REPOSITORY"]
    expected_digest = expected_digest.removeprefix("sha256:")
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            and re.fullmatch(r"[1-9][0-9]*", artifact_id)
            and DIGEST.fullmatch(expected_digest), "Invalid staged artifact reference")
    prefix = f"/repos/{repo}/actions"
    rows = complete_list(data(f"{prefix}/runs/{run}/artifacts?per_page=100"), "artifacts")
    selected = [a for a in rows if a["name"] == f"linux-{toolchain}-distribution-stage-{attempt}"]
    require(len(selected) == 1 and selected[0]["id"] == int(artifact_id)
            and selected[0]["expired"] is False
            and selected[0]["digest"] == "sha256:" + expected_digest, "Wrong Linux provider stage")
    with request(f"{prefix}/artifacts/{artifact_id}/zip") as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https", "Non-HTTPS provider storage")
        blob = response.read(MAX_BYTES + 1)
    require(len(blob) <= MAX_BYTES and digest(blob) == expected_digest, "Provider stage hash mismatch")
    manifest, payload, roles = validate_stage(read_zip(blob), revision, run, attempt, toolchain)
    return manifest, payload, roles, expected_digest


def receipt(role, artifact_id, expected_digest, manifest):
    return {"role": role, "compiler": manifest["compiler"], "artifact": int(artifact_id),
            "sha256": expected_digest, "revision": manifest["revision"], "manifest": digest(json_bytes(manifest))}


def consume(toolchain, role, artifact_id, expected_digest, destination):
    manifest, _, roles, expected_digest = retrieve(toolchain, artifact_id, expected_digest)
    require(fingerprint(toolchain) == manifest["toolchain"], "Consumer toolchain identity differs")
    os.environ.pop("GH_TOKEN", None)
    clean_checkout(manifest["revision"])
    prefix = destination / "original-installation"
    extract_verified(prefix, roles[role])
    test_root = destination / "consumer"
    test_root.mkdir()
    args = ["cmake", f"-DUE_BUILD_DIR={test_root}", "-DUE_CONFIG=Release",
            f"-DUE_COMPILER={COMPILERS[toolchain][2]}", f"-DUE_EXPECTED_VERSION={manifest['version']}",
            "-DUE_PACKAGE_INSTALL_DIR=lib/cmake/UniversalEngine", "-DUE_DATA_INSTALL_DIR=share/UniversalEngine",
            "-DUE_EXECUTABLE_SUFFIX=", "-DUE_CI_HANDOFF=ON"]
    if role == "installed":
        args += [f"-DUE_CI_INSTALLED_PREFIX={prefix}"]
    else:
        args += [f"-DUE_SDK_PREFIX={prefix}", f"-DUE_SDK_PROFILE={role}"]
    command(*args, "-P", "tests/SdkTests.cmake")
    clean_checkout(manifest["revision"])
    print(RECEIPT + json.dumps(receipt(role, artifact_id, expected_digest, manifest), sort_keys=True))


def require_consumers(jobs, read_logs, artifact_id, expected_digest, manifest):
    names = {f"Distribution work / Linux / {COMPILERS[manifest['compiler']][0]} / {role}": role for role in ROLES}
    selected = [job for job in jobs if job["name"] in names]
    require(len(selected) == len(names) and {j["name"] for j in selected} == set(names)
            and len({j["id"] for j in selected}) == len(names), "Missing or duplicate Linux consumer jobs")
    for job in selected:
        role = names[job["name"]]
        require(job["status"] == "completed" and job["conclusion"] == "success"
                and any(step["name"] == "Qualify staged SDK" and step["conclusion"] == "success"
                        for step in job["steps"]), "Linux consumer failed or skipped")
        rows = [line for line in read_logs(job["id"]).splitlines() if RECEIPT in line]
        require(len(rows) == 1, "Missing or duplicate Linux consumer receipt")
        match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z " + re.escape(RECEIPT) + r"(\{.*\})", rows[0])
        require(match is not None and json.loads(match[1]) == receipt(role, artifact_id, expected_digest, manifest),
                "Wrong Linux consumer receipt")


def finalize(toolchain, artifact_id, expected_digest, destination):
    require(all(os.environ[name] == "success" for name in
                ("IMPACT_RESULT", "PRODUCER_RESULT", "CONSUMERS_RESULT")), "Incomplete Linux qualification")
    revision, run, attempt = context()
    manifest, payload, _, expected_digest = retrieve(toolchain, artifact_id, expected_digest)
    prefix = f"/repos/{os.environ['GITHUB_REPOSITORY']}/actions"
    jobs = complete_list(data(f"{prefix}/runs/{run}/attempts/{attempt}/jobs?per_page=100"), "jobs")
    require_consumers(jobs, lambda jid: logs(f"{prefix}/jobs/{jid}/logs"), artifact_id, expected_digest, manifest)
    clean_checkout(revision)
    write_tree(destination, payload)
    print("Linux distribution qualification: all three SDK roles passed on the same staged bytes and modes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("toolchain", choices=COMPILERS)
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
        prepare(args.toolchain, args.build.resolve(), args.destination.resolve())
    elif args.mode == "consume":
        consume(args.toolchain, args.role, args.artifact_id, args.digest, args.destination.resolve())
    else:
        finalize(args.toolchain, args.artifact_id, args.digest, args.destination.resolve())


if __name__ == "__main__":
    main()
