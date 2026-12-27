"""Exercise the actual Linux policy on an isolated GitHub-hosted runner.

Never execute candidate code as root. The test administrator provisions
only a newly created fixed directory and removes only its own files.
The approved build, runner and import closure are test assumptions,
not production provenance.
"""
import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def admin(*args):
    subprocess.run(["sudo", "-n", *map(str, args)], check=True, timeout=10)


def main():
    require(os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and os.environ.get("UE_QUALIFY_REMOTE") == "ON"
            and os.getuid() != 0, "Hosted non-root policy test only")
    host, native, external, fixture = map(Path, sys.argv[1:])
    root = Path("/var/lib/universal-engine-capacity")
    require(not root.exists() and not root.is_symlink(), "Deployment path already exists")
    native_dest = root / "libue_capacity_native.so"
    external_dest = root / "ue_capacity_external"
    manifest_dest = root / "deployment.approval"
    receipt_dir = root / "receipt"
    receipt = receipt_dir / "capacity-receipt.txt"
    manifest = fixture / "hosted-approval.txt"
    manifest.write_bytes(
        (f"schema=1\napproval=hosted-policy-test\nnative_sha256={digest(native)}\n"
         f"external_sha256={digest(external)}\nreceipt=on\n").encode("ascii"))

    def run(*args, expected=0, environment=None):
        # The approved test launcher supplies a minimal, known environment
        # rather than inheriting the CI toolchain's loader overrides.
        if environment is None:
            environment = {"LC_ALL": "C"}
        result = subprocess.run([str(host), *map(str, args)], capture_output=True,
                                text=True, timeout=15, check=False, cwd="/",
                                env=environment)
        require(result.returncode == expected and not result.stderr,
                f"Policy command failed: {result.returncode} {result.stdout} {result.stderr}")
        return result.stdout

    def execute(plan, request):
        return json.loads(run("compose", "--profile", "ue.capacity", "--plan", plan,
                              "--request", request, "--outcome-schema", "2"))

    require(run("list") == "No declared profiles.\n", "Unprovisioned profile exposed")
    admin("mkdir", "-m", "0755", "--", root)
    try:
        admin("install", "-o", "root", "-g", "root", "-m", "0644", "--", native, native_dest)
        admin("install", "-o", "root", "-g", "root", "-m", "0755", "--", external, external_dest)
        admin("install", "-d", "-o", os.getuid(), "-g", os.getgid(), "-m", "0700", "--", receipt_dir)
        require(run("list") == "No declared profiles.\n", "Missing manifest admitted")
        admin("install", "-o", "root", "-g", "root", "-m", "0644", "--", manifest, manifest_dest)
        # Observe actual protected ancestry without changing shared runner
        # directories or relaxing the production policy.
        for directory in (Path("/"), Path("/var"), Path("/var/lib"), root, Path("/dev")):
            info = directory.lstat()
            require(stat.S_ISDIR(info.st_mode) and info.st_uid == 0
                    and not info.st_mode & 0o022,
                    f"Unprotected test ancestry: {directory}, uid={info.st_uid}, "
                    f"mode={stat.S_IMODE(info.st_mode):04o}")
        for original, installed in ((native, native_dest), (external, external_dest)):
            info = installed.lstat()
            require(stat.S_ISREG(info.st_mode) and info.st_uid == 0
                    and info.st_nlink == 1 and not info.st_mode & 0o6022
                    and 0 < info.st_size <= 16 * 1024 * 1024
                    and digest(original) == digest(installed),
                    f"Test artifact violates policy: {installed.name}, "
                    f"bytes={info.st_size}, mode={stat.S_IMODE(info.st_mode):04o}")
        decision = run("--test-initial-policy").strip()
        require(decision == "admitted", f"Initial policy refused: {decision}")
        require("Declared profile: ue.capacity" in run("list"),
                "Profile construction refused after initial admission")
        require(run("list", environment={"LC_ALL": "C", "LD_UE_TEST_CONTROL": "1"})
                == "No declared profiles.\n", "Loader override environment admitted")
        request = fixture / "hosted-request.json"
        request.write_text(json.dumps({"schema": 1, "plan": {"id": "ue.capacity.plan",
            "version": "1.0.0"}, "inputs": {"input": {"type": "uint64", "value": "4097"}},
            "timeout_ms": 15000}), encoding="ascii")
        result = execute(fixture / "capacity-plan.json", request)
        require(result["outputs"]["output"]["value"] == "8192"
                and result["producer_calls"] == 1
                and result["external"]["confirmed_success"] == 1
                and result["cleanup"] == "complete", "Incorrect real mixed outcome")
        protected = execute(fixture / "receipt-plan.json", fixture / "capacity-request.json")
        require(protected["outputs"]["output"]["value"] == "8192"
                and protected["effects_completed"] == 1
                and receipt.read_bytes() == b"capacity_bytes=8192\n",
                "Incorrect real protected outcome")
        admin("chmod", "0666", "--", external_dest)
        require(run("list") == "No declared profiles.\n", "Writable artifact admitted")
        admin("chmod", "0755", "--", external_dest)
        admin("install", "-o", "root", "-g", "root", "-m", "0755", "--", native, external_dest)
        require(run("list") == "No declared profiles.\n", "Altered external artifact admitted")
        print("Hosted protected capacity policy: positive, missing approval, writable and altered artifact controls passed")
    finally:
        if receipt.exists():
            receipt.unlink()
        admin("rm", "-f", "--", native_dest, external_dest, manifest_dest)
        if receipt_dir.exists():
            admin("rmdir", "--", receipt_dir)
        admin("rmdir", "--", root)


if __name__ == "__main__":
    main()
