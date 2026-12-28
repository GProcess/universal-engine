"""Verify the exact release producer pair before binding it to a dormant host."""
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile

import windows_distribution as windows
from windows_distribution import clean_checkout, digest, require

WINDOWS = os.name == "nt"
SUFFIX = ".exe" if WINDOWS else ""
NATIVE = "ue_capacity_native.dll" if WINDOWS else "libue_capacity_native.so"
EXTERNAL = "ue_capacity_external" + SUFFIX
HOST = "universal-engine-capacity-host" + SUFFIX


def identity(path):
    info = path.lstat()
    require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1
            and not getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
            and 0 < info.st_size <= 16 * 1024 * 1024, "Invalid release file")
    data = path.read_bytes()
    after = path.lstat()
    require(len(data) == info.st_size and os.path.samestat(info, after)
            and info.st_ctime_ns == after.st_ctime_ns and info.st_mtime_ns == after.st_mtime_ns,
            "Release file changed")
    return digest(data)


def verify_pair(build):
    # This fixture is never installed. It exercises the staged pair with a
    # closed receipt gate and checks observed results before pins are emitted.
    fixture = build / ("ue_capacity_mixed_fixture" + SUFFIX)
    examples = Path("examples/host").resolve()
    pins = {name: identity(build / name) for name in (NATIVE, EXTERNAL)}
    with tempfile.TemporaryDirectory(dir=build) as directory:
        stage = Path(directory)
        for name, pin in pins.items():
            shutil.copy(build / name, stage / name)
            require(identity(stage / name) == pin, "Staging changed a producer")
        receipt = stage / "capacity-receipt.txt"
        command = [fixture, stage / NATIVE, pins[NATIVE], stage / EXTERNAL, receipt, "deny",
                   "compose", "--profile", "ue.capacity.test", "--plan", examples / "capacity-plan.json",
                   "--request", examples / "capacity-request.json", "--outcome-schema", "2"]
        result = subprocess.run(command, cwd=stage, capture_output=True, timeout=30)
        require(not result.returncode and not result.stderr and set(stage.iterdir()) ==
                {stage / NATIVE, stage / EXTERNAL}, "Staged pair failed isolation check")
        outcome = json.loads(result.stdout)
        require(outcome["schema"] == 2 and outcome["ok"] and outcome["cleanup"] == "complete"
                and outcome["completed_leaves"] == 2 and outcome["producer_calls"] == 1
                and outcome["external"]["confirmed_success"] == 1
                and not outcome["external_cleanup_unconfirmed"] and not outcome["effects_entered"]
                and outcome["managed_effect"] == "none"
                and outcome["outputs"] == {"output": {"type": "uint64", "value": "8192"}},
                "Unexpected mixed qualification result")
        for name, pin in pins.items():
            require(identity(stage / name) == identity(build / name) == pin, "Producer changed")
    return pins


def main():
    compiler, directory = sys.argv[1:]
    build = Path(directory).resolve()
    revision = os.environ["GITHUB_SHA"]
    clean_checkout(revision)
    info = (build / "ue-build-info/Release/build-info.txt").read_bytes()
    if WINDOWS:
        require(compiler == "msvc", "Unexpected compiler")
        metadata = windows.metadata(info, revision)
    else:
        import linux_distribution as linux
        metadata = linux.metadata(info, revision, compiler)
    require(metadata["version"] == (build / "host-release-version.txt").read_text().strip(),
            "Version mismatch")
    pins = verify_pair(build)
    clean_checkout(revision)
    print("Verified release producers:", revision, compiler, json.dumps(pins, sort_keys=True), flush=True)
    subprocess.run(["cmake", "-S", ".", "-B", build, "-DUE_BUILD_CAPACITY_PACKAGE=ON",
                    "-DUE_CAPACITY_REVISION=" + revision,
                    "-DUE_CAPACITY_NATIVE_SHA256=" + pins[NATIVE],
                    "-DUE_CAPACITY_EXTERNAL_SHA256=" + pins[EXTERNAL]], check=True)
    subprocess.run(["cmake", "--build", build, "--target", "ue_ci_stage_package"], check=True)
    extracted = build / "ue-package-work/Release/complete/extracted/share/UniversalEngine"
    bundle = extracted / "capacity"
    for name in (HOST, NATIVE, EXTERNAL):
        actual = identity(bundle / name)
        require(actual == identity(build / name) and (name == HOST or actual == pins[name]),
                "Unverified packaged bytes")
        print("Extracted capacity file:", name, actual, flush=True)
    clean_checkout(revision)


if __name__ == "__main__":
    main()
