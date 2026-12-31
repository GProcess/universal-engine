#!/usr/bin/env python3
"""Task 118: verified side-by-side Runtime migration on disposable runners."""
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
from urllib.request import urlopen

import linux_distribution as linux
import windows_distribution as windows

REPOSITORY = "GProcess/universal-engine"
BRANCH = "dev/task-118-integrated-qualification"
TITLE = "Task 118 — Integrated qualification"
PREVIOUS = "6e09d5d0479aa3510bc6e4f27f6b97a919a93118"
PUBLISHED_VERSION = "1.2.0"
VERSION = "1.3.0"
RELEASE = "https://github.com/" + REPOSITORY + "/releases/download/v" + PUBLISHED_VERSION + "/"
BASELINE = {
    "gcc": ("e7842f3acb8e2282a910d6cc9afa6a1fb1a1c0e527df0216b934b9a319992a40", 380185),
    "msvc": ("653320ddd8b896c93bd1b2880b18f9c41863498feb9869636af69484c44a09c2", 335476),
}
SDK_BASELINE = {
    "gcc": ("0806871ea6173e1a56e557728d8371df2bba95411f327bc3d43a8f8bb2a117cd", 737678),
    "msvc": ("c384dbd072171d48963149a59b9498919bcf3b39339ef89d764d73cb9ae63a4e", 987092),
}
require = windows.require
digest = windows.digest


def authorized(env, event):
    if (env.get("GITHUB_ACTIONS") != "true"
            or env.get("RUNNER_ENVIRONMENT") != "github-hosted"
            or env.get("GITHUB_REPOSITORY") != REPOSITORY
            or env.get("UE_QUALIFY_REMOTE") != "ON"):
        return False
    if env.get("GITHUB_EVENT_NAME") == "pull_request":
        pr = event.get("pull_request", {})
        head = pr.get("head", {})
        return (head.get("repo", {}).get("full_name") == REPOSITORY
                and head.get("ref") == BRANCH
                and pr.get("base", {}).get("ref") == "main")
    return (env.get("GITHUB_EVENT_NAME") == "push"
            and env.get("GITHUB_REF") == "refs/heads/main"
            and event.get("forced") is False
            and event.get("head_commit", {}).get("message", "").startswith(TITLE))


def download_exact(name, size, expected):
    require(bool(name) and windows.safe_path(name) == name and "/" not in name
            and windows.DIGEST.fullmatch(expected) and 0 < size <= windows.MAX_BYTES,
            "Invalid release asset identity")
    with urlopen(RELEASE + name, timeout=60) as response:
        require(response.geturl().startswith("https://"), "Non-HTTPS release response")
        blob = response.read(size + 1)
    require(len(blob) == size and digest(blob) == expected, "Pinned release asset mismatch")
    sidecar = f"{expected}  {name}\n".encode()
    with urlopen(RELEASE + name + ".sha256", timeout=60) as response:
        require(response.geturl().startswith("https://"), "Non-HTTPS sidecar response")
        actual = response.read(len(sidecar) + 1)
    require(actual == sidecar, "Pinned release sidecar mismatch")
    return blob


def archive_name(compiler, profile, version):
    return (windows.archive_name(version, profile) if compiler == "msvc"
            else linux.archive_name(version, compiler, profile))


def previous_profile(compiler, profile, pins):
    name = archive_name(compiler, profile, PUBLISHED_VERSION)
    expected, size = pins[compiler]
    blob = download_exact(name, size, expected)
    if compiler == "msvc":
        files = windows.read_zip(blob)
        info = windows.metadata(files[windows.META], PREVIOUS)
    else:
        files = linux.read_tar(blob)
        info = linux.metadata(files[windows.META][0], PREVIOUS, compiler)
    require(info["version"] == PUBLISHED_VERSION, "Wrong published profile identity")
    print(f"IQ-118 published {profile}: {compiler} revision={PREVIOUS} sha256={expected}", flush=True)
    return files


def snapshot(root):
    files = windows.read_tree(root)
    return ({name: (digest(blob), stat.S_IMODE((root / name).stat().st_mode))
             for name, blob in files.items()},
            sorted(path.relative_to(root).as_posix() for path in root.rglob("*")
                   if path.is_dir()))


def extract(root, files, compiler):
    if compiler == "msvc":
        windows.write_tree(root, files)
        require(windows.read_tree(root) == files, "Extracted ZIP content mismatch")
    else:
        linux.extract_verified(root, files)
        actual = windows.read_tree(root)
        require({name: (blob, stat.S_IMODE((root / name).stat().st_mode))
                 for name, blob in actual.items()} == files, "Extracted TAR content/mode mismatch")


def private_root(root):
    if sys.platform == "win32":
        sid = subprocess.run(
            ["pwsh", "-NoProfile", "-NonInteractive", "-Command",
             "[Security.Principal.WindowsIdentity]::GetCurrent().User.Value"],
            check=True, capture_output=True, text=True, timeout=10).stdout.strip()
        require(sid.startswith("S-1-") and all(part.isdigit() for part in sid.split("-")[1:]),
                "Invalid current user SID")
        subprocess.run(["icacls.exe", str(root), "/inheritance:r", "/grant:r",
                        f"*{sid}:(OI)(CI)F"], check=True, capture_output=True, timeout=10)
    else:
        root.chmod(0o700)


def run(cwd, executable, args, expected_stdout, expected_stderr="", expected_code=0):
    result = subprocess.run([executable, *args], cwd=cwd, text=True,
                            capture_output=True, timeout=15)
    require((result.returncode, result.stdout, result.stderr) ==
            (expected_code, expected_stdout, expected_stderr), "Unexpected installed command result")


def progress(cwd, host, state, next_index, *args):
    run(cwd, host, ["checkpoint", args[0], state, *args[1:]],
        f"Checkpoint schema=2 next={next_index} total=8 generation={next_index + 1}\n")


def refuse(cwd, host, state, *args):
    before = snapshot(state)
    run(cwd, host, ["checkpoint", args[0], state, *args[1:]],
        "", "Error: checkpoint refused.\n", 1)
    require(snapshot(state) == before, "Refusal modified checkpoint")


def installed_service(host):
    if sys.platform == "win32":
        args = ["pwsh", "-NoProfile", "-NonInteractive", "-File",
                ".github/scripts/qualify_service_windows.ps1", str(host)]
    else:
        args = [sys.executable, "-B", ".github/scripts/qualify_service_linux.py", str(host)]
    subprocess.run(args, check=True, timeout=240)


def local_walkthrough(root, host, driver, prefix):
    config = prefix / "share/UniversalEngine/examples/host/config.json"
    run(root, host, ["--version"], f"Universal Engine Host {VERSION}\n")
    run(root, host, ["check", "--config", config], "Host check: OK\n")
    result = subprocess.run([host, "foreground", "--config", config],
                            input="check\ncheck\ndrain\n", cwd=root, text=True,
                            capture_output=True, timeout=15)
    require((result.returncode, result.stdout, result.stderr) ==
            (0, "Host foreground: ready\nHost check: OK\nHost check: OK\n"
                "Host foreground: stopped\n", ""), "Unexpected installed foreground result")
    # The previously built, noninstalled launcher exercises the actual
    # extracted host with fresh private channels, refusal and lost-reply
    # controls. It is not a second installed authority mechanism.
    subprocess.run([driver, host], cwd=root, check=True, timeout=120)
    print("IQ-118 extracted host foreground and local control passed", flush=True)


def migration(root, compiler, prior, candidate, control_driver):
    old, active, inactive = root / "previous", root / "current", root / "inactive"
    state = root / "state"
    state.mkdir(mode=0o700)
    suffix = ".exe" if compiler == "msvc" else ""
    app = "bin/universal-engine" + suffix
    host = "bin/universal-engine-host" + suffix
    extract(old, prior, compiler)
    extract(active, candidate, compiler)
    old_before, current_before = snapshot(old), snapshot(active)
    run(root, old / app, ["--version"], f"Universal Engine {PUBLISHED_VERSION}\n")
    run(root, active / app, ["--version"], f"Universal Engine {VERSION}\n")
    local_walkthrough(root, active / host, control_driver, active)
    progress(root, active / host, state, 0, "initialize")
    progress(root, active / host, state, 1, "resume", "1")
    retained = snapshot(state)

    # All commands have exited. Select the old executable without passing it
    # state from a feature that it did not provide. Relocation is explicit.
    active.rename(inactive)
    run(root, old / app, ["--version"], f"Universal Engine {PUBLISHED_VERSION}\n")
    require(snapshot(old) == old_before and snapshot(state) == retained,
            "Rollback modified the previous deployment or retained state")
    progress(root, inactive / host, state, 1, "inspect")
    require(snapshot(state) == retained, "Inspection modified retained state")
    require(snapshot(inactive) == current_before, "Relocation modified deployment")
    shutil.rmtree(inactive)
    require(not inactive.exists() and snapshot(state) == retained, "Removal modified state")

    # Re-extract the original verified candidate, not files from a build tree.
    extract(active, candidate, compiler)
    progress(root, active / host, state, 1, "inspect")
    require(snapshot(state) == retained, "Reinstallation modified state")
    progress(root, active / host, state, 2, "resume", "2")
    refuse(root, active / host, state, "resume", "2")
    progress(root, active / host, state, 2, "inspect")
    good = snapshot(state)

    invalid = root / "invalid"
    invalid.mkdir(mode=0o700)
    progress(root, active / host, invalid, 0, "initialize")
    record = invalid / "progress.bin"
    blob = bytearray(record.read_bytes())
    require(len(blob) == 40, "Unexpected checkpoint fixture size")
    blob[-1] ^= 1
    record.write_bytes(blob)
    refuse(root, active / host, invalid, "inspect")
    refuse(root, active / host, invalid, "resume", "1")

    (state / "progress.tmp").write_bytes((state / "progress.bin").read_bytes())
    refuse(root, active / host, state, "inspect")
    refuse(root, active / host, state, "resume", "3")
    # The fixture owns this deliberately introduced stage. Quarantine it
    # rather than promote it or imply automatic recovery.
    (state / "progress.tmp").rename(root / "quarantined-stage")
    require(snapshot(state) == good, "Quarantine changed confirmed state")
    progress(root, active / host, state, 2, "inspect")
    installed_service(active / host)
    require(snapshot(state) == good and snapshot(old) == old_before
            and snapshot(active) == current_before, "Installed trial modified protected files")
    print("IQ-118 extracted Runtime: relocation, rollback, state retention, explicit resume,"
          " invalid/stale/ambiguous refusal and native service trial passed", flush=True)


def sdk_compatibility(root, compiler, previous, candidate):
    old, active = root / "previous-sdk", root / "current-sdk"
    extract(old, previous, compiler)
    extract(active, candidate, compiler)
    old_before, current_before = snapshot(old), snapshot(active)
    source = old / "share/UniversalEngine/examples/sdk-consumer"
    config = active / "lib/cmake/UniversalEngine"
    build = root / "old-consumer"
    cxx = "cl" if compiler == "msvc" else linux.COMPILERS[compiler][2]
    # The source comes from the immutable published SDK. Only the extracted
    # candidate SDK supplies headers, package configuration and libraries.
    subprocess.run(["cmake", "-S", source, "-B", build, "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_CXX_COMPILER={cxx}",
                    f"-DUE_REQUIRED_VERSION={VERSION}", f"-DUE_SDK_CONFIG_DIR={config}",
                    "-DUE_BUILD_ABI_EXAMPLE=OFF", "-DUE_BUILD_NATIVE_LOADER_EXAMPLE=OFF",
                    "-DUE_BUILD_EXTERNAL_PROCESS_EXAMPLE=OFF", "-DUE_BUILD_REMOTE_EXAMPLE=OFF"],
                   check=True, timeout=90)
    subprocess.run(["cmake", "--build", build, "--target", "ue-sdk-consumer"],
                   check=True, timeout=180)
    suffix = ".exe" if compiler == "msvc" else ""
    run(build, build / ("ue-sdk-consumer" + suffix), [], f"Universal Engine {VERSION}\n")
    require(snapshot(old) == old_before and snapshot(active) == current_before,
            "Compatibility test modified an SDK prefix")
    print("IQ-118 published SDK consumer linked to extracted candidate SDK and passed", flush=True)


def main():
    compiler, directory = sys.argv[1:]
    require(compiler == ("msvc" if sys.platform == "win32" else "gcc")
            and sys.platform in ("win32", "linux"), "Unsupported installed trial")
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    require(authorized(os.environ, event) and "GH_TOKEN" not in os.environ,
            "Outside authorized installed qualification")
    revision, run_id, attempt = windows.context()
    windows.clean_checkout(revision)
    staged = Path(directory).resolve(strict=True)
    require(staged.name == "Release" and staged.parent.name == "ue-distribution-staged",
            "Unexpected staged distribution location")
    suffix = ".exe" if compiler == "msvc" else ""
    control_driver = (staged.parents[1] / ("ue_host_control_tests" + suffix)).resolve(strict=True)
    require(control_driver.is_file(), "Missing qualified local-control launcher")
    payload = windows.read_tree(staged)
    profiles = (windows.archive_profiles(payload, VERSION, revision) if compiler == "msvc"
                else linux.archive_profiles(payload, VERSION, revision, compiler))
    runtime = archive_name(compiler, "runtime", VERSION)
    print(f"IQ-118 candidate Runtime: {compiler} revision={revision} run={run_id}"
          f" attempt={attempt} sha256={digest(payload[runtime])}", flush=True)
    prior = previous_profile(compiler, "runtime", BASELINE)
    old_sdk = previous_profile(compiler, "sdk", SDK_BASELINE)
    with tempfile.TemporaryDirectory(prefix="ue-iq118-", dir=os.environ["RUNNER_TEMP"]) as path:
        root = Path(path).resolve(strict=True)
        private_root(root)
        migration(root, compiler, prior, profiles["runtime"], control_driver)
        sdk_compatibility(root, compiler, old_sdk, profiles["sdk"])
    require(not root.exists(), "Test-owned installation remains")
    windows.clean_checkout(revision)
    print("IQ-118 Runtime trial and test-owned cleanup passed", flush=True)


if __name__ == "__main__":
    main()
