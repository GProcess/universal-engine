"""Task 118: migration and rollback of verified Applications deployments."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from audit_applications import unpack
from qualify_installed_migration import (PREVIOUS, PUBLISHED_VERSION, VERSION, authorized, digest,
    download_exact, private_root, require, snapshot)
import linux_distribution as linux
import windows_distribution as windows

BASELINE = {
    "gcc": ("05501cc695c5c4a3f55c718a50cc7a5a0377f0d7d856865b3d28ca45a58cff5b", 2550549),
    "msvc": ("55bf95b0e32e5e4b07b0951b4d608268487986648cbcdfc3ceb0cf83ebe0fcbc", 1195510),
}


def identity(compiler):
    return (("windows-x64-msvc", "zip", ".exe") if compiler == "msvc"
            else ("linux-x64-gcc", "tar.gz", ""))


def archive_name(compiler, version):
    target, fmt, _ = identity(compiler)
    return f"universal-engine-{version}-{target}-release-applications.{fmt}"


def verify(blob, compiler, revision, version):
    _, fmt, suffix = identity(compiler)
    files = unpack(blob, fmt)
    require(len(files) == 31, "Unexpected Applications inventory")
    sums = "".join(f"{digest(files[name])}  {name}\n"
                   for name in sorted(files) if name != "SHA256SUMS")
    require(files["SHA256SUMS"] == sums.encode(), "Applications payload digest mismatch")
    info = (windows.metadata(files["build-info.txt"], revision) if compiler == "msvc"
            else linux.metadata(files["build-info.txt"], revision, compiler))
    require(info["version"] == version, "Wrong Applications version")
    pins = json.loads(files["deployment.json"])
    require(set(pins) == {"rust", "target", "parser", "worker", "guest"}
            and all(isinstance(pins[name], str) and windows.DIGEST.fullmatch(pins[name])
                    for name in ("parser", "worker", "guest")), "Invalid deployment identity")
    require(digest(files["bin/applications/parser" + suffix]) == pins["parser"]
            and digest(files["bin/applications/worker" + suffix]) == pins["worker"]
            and (pins["parser"] + pins["worker"] + pins["guest"]).encode()
            in files["bin/universal-engine-applications" + suffix], "Deployment binding mismatch")
    return files


def extract(root, files, compiler):
    windows.write_tree(root, files)
    if compiler == "gcc":
        for name in files:
            (root / name).chmod(0o755 if name.startswith("bin/") else 0o644)
    require(windows.read_tree(root) == files, "Extracted Applications content mismatch")


def exercise(root, prefix, suffix, observer):
    host = prefix / ("bin/universal-engine-applications" + suffix)
    subprocess.run([sys.executable, "-I", "-B", observer, host, "--installed"],
                   cwd=root, check=True, timeout=90)


def main():
    compiler, directory = sys.argv[1:]
    require(compiler == ("msvc" if sys.platform == "win32" else "gcc")
            and sys.platform in ("win32", "linux"), "Unsupported Applications trial")
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    require(authorized(os.environ, event) and "GH_TOKEN" not in os.environ,
            "Outside authorized Applications qualification")
    revision, run, attempt = windows.context()
    windows.clean_checkout(revision)
    _, _, suffix = identity(compiler)
    name = archive_name(compiler, VERSION)
    path = Path(directory).resolve(strict=True)
    require({p.name for p in path.iterdir()} == {name, name + ".sha256"},
            "Unexpected candidate Applications archives")
    blob = (path / name).read_bytes()
    require((path / (name + ".sha256")).read_bytes() == f"{digest(blob)}  {name}\n".encode(),
            "Candidate Applications sidecar mismatch")
    current = verify(blob, compiler, revision, VERSION)
    old_hash, old_size = BASELINE[compiler]
    old_name = archive_name(compiler, PUBLISHED_VERSION)
    previous = verify(download_exact(old_name, old_size, old_hash), compiler, PREVIOUS, PUBLISHED_VERSION)
    print(f"IQ-118 Applications: {compiler} previous={PREVIOUS} sha256={old_hash}"
          f" current={revision} sha256={digest(blob)} run={run} attempt={attempt}", flush=True)
    observer = Path("tests/interop/applications.py").resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="ue-iq118-apps-", dir=os.environ["RUNNER_TEMP"]) as path:
        root = Path(path).resolve(strict=True)
        private_root(root)
        old, active, inactive = root / "previous", root / "current", root / "inactive"
        extract(old, previous, compiler)
        extract(active, current, compiler)
        old_before, current_before = snapshot(old), snapshot(active)
        exercise(root, old, suffix, observer)
        exercise(root, active, suffix, observer)
        active.rename(inactive)
        exercise(root, inactive, suffix, observer)
        exercise(root, old, suffix, observer)
        require(snapshot(old) == old_before and snapshot(inactive) == current_before,
                "Applications trial modified a deployment")
    require(not root.exists(), "Test-owned Applications installation remains")
    windows.clean_checkout(revision)
    print("IQ-118 Applications upgrade, relocation, rollback and cleanup passed", flush=True)


if __name__ == "__main__":
    main()
