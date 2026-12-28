"""Qualify the extracted Complete bundle on a disposable non-root hosted runner."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from capacity_package import EXTERNAL, HOST, NATIVE, identity, require


def admin(*args):
    subprocess.run(["sudo", "-n", *map(str, args)], check=True, timeout=10)


def main():
    require(os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and os.environ.get("UE_QUALIFY_REMOTE") == "ON"
            and sys.platform == "linux" and os.getuid() != 0, "Isolated Linux runner required")
    root = Path("/var/lib/universal-engine-capacity")
    data = Path(sys.argv[1]).resolve()
    examples = data / "examples/host"
    bundle = data / "capacity"
    approval = root / "deployment.approval"
    target = root / "receipt/capacity-receipt.txt"
    host = root / HOST

    def run(*args, expected=0, executable=host):
        command = [executable, *args]
        result = subprocess.run(command, cwd="/", env={"LC_ALL": "C"}, capture_output=True, timeout=25)
        require(result.returncode == expected and not result.stderr, "Unexpected installed command status")
        return result.stdout.decode("utf-8")

    def refused():
        require(run("list") == "No declared profiles.\n", "Unexpected admission")

    def compose(plan):
        return ("compose", "--profile", "ue.capacity", "--plan", examples / (plan + "-plan.json"),
                "--request", examples / (plan + "-request.json"), "--outcome-schema", "2")

    def denied():
        outcome = json.loads(run(*compose("receipt"), expected=1))
        require(not outcome["ok"] and not outcome["effects_entered"] and outcome["outputs"] is None
                and not target.exists(), "Receipt authority bypass")

    # mkdir must succeed exclusively before any installation or cleanup.
    admin("mkdir", "-m", "0755", "--", root)
    try:
        for name in (HOST, NATIVE, EXTERNAL):
            admin("install", "-o", "root", "-g", "root", "-m", "0644" if name == NATIVE else "0755",
                  "--", bundle / name, root / name)
            require(identity(root / name) == identity(bundle / name), "Installed identity mismatch")
        refused()
        prefix = (f"schema=2\nrevision={os.environ['GITHUB_SHA']}\nhost_sha256={identity(host)}\n"
                  f"native_sha256={identity(root / NATIVE)}\nexternal_sha256={identity(root / EXTERNAL)}\n")

        def approve(operator, setting):
            with tempfile.NamedTemporaryFile() as document:
                document.write((prefix + f"operator={operator}\napproval=hosted-test\n"
                                f"receipt={setting}\n").encode("ascii"))
                document.flush()
                admin("install", "-o", "root", "-g", "root", "-m", "0644", "--", document.name, approval)

        approve(0, "off")
        refused()
        approve(os.getuid(), "off")
        require(run("list", executable=bundle / HOST) == "No declared profiles.\n",
                "Uninstalled image borrowed approval")
        require("Declared profile: ue.capacity\n" in run("list"), "Approved profile missing")
        denied()
        # Legacy native-only activation must not launch a mixed profile.
        activation = subprocess.run([host, "activate", "--profile", "ue.capacity"], cwd="/",
                                    env={"LC_ALL": "C"}, capture_output=True, timeout=15)
        require(activation.returncode == 1 and not activation.stdout
                and activation.stderr == b"Error: profile operation failed.\n",
                "Legacy activation accepted a mixed profile")
        binary = data.parents[1] / "bin"
        cases = {
            "legacy": (binary / "universal-engine", ("--version",)),
            "passive": (binary / "universal-engine-host", ("--version",)),
            "discovery": (host, ("list",)),
            "invoke": (host, ("invoke", "--profile", "ue.capacity", "--request",
                              examples / "block-count.json", "--outcome-schema", "2")),
            "compose": (host, compose("capacity")),
        }
        for name, (executable, args) in cases.items():
            output = run(*args, executable=executable)
            if name in ("invoke", "compose"):
                value = "8192" if name == "compose" else "2"
                outcome = json.loads(output)
                require(outcome["ok"] and outcome["outputs"]["output"]["value"] == value
                        and outcome["cleanup"] == "complete" and outcome["managed_effect"] == "none"
                        and not outcome["external_cleanup_unconfirmed"]
                        and outcome["external"]["confirmed_success"] == int(name == "compose"),
                        "Incorrect installed result")
            else:
                require(output.startswith("Declared profile: ue.capacity\n" if name == "discovery"
                                          else "Universal Engine "), "Unexpected installed output")
        probe = Path(sys.argv[2]).resolve()
        subprocess.run([probe, binary / "universal-engine", binary / "universal-engine-host", host],
                       cwd=examples, env={"LC_ALL": "C"}, check=True, timeout=120)
        require(not target.exists(), "Unexpected benchmark effect")
        approve(os.getuid(), "on")
        denied()
        admin("install", "-d", "-o", os.getuid(), "-g", os.getgid(), "-m", "0700", "--", target.parent)
        approve(os.getuid(), "off")
        denied()
        approve(os.getuid(), "on")
        outcome = json.loads(run(*compose("receipt")))
        require(outcome["ok"] and outcome["effects_completed"] == 1
                and outcome["external"]["confirmed_success"] == 2 and outcome["cleanup"] == "complete"
                and target.read_bytes() == b"capacity_bytes=8192\n", "Receipt not observed")
        original = target.stat()
        run(*compose("receipt"), expected=1)
        require(target.stat().st_ino == original.st_ino and target.stat().st_mtime_ns == original.st_mtime_ns
                and target.read_bytes() == b"capacity_bytes=8192\n", "Receipt overwritten")
        # Leave the valid approval in place while changing one trust input.
        admin("chmod", "0666", "--", approval)
        refused()
        admin("chmod", "0644", "--", approval)
        admin("mv", "--", root / NATIVE, root / "original")
        admin("ln", "-s", "--", root / "original", root / NATIVE)
        refused()
        admin("unlink", "--", root / NATIVE)
        admin("mv", "--", root / "original", root / NATIVE)
        require("Declared profile: ue.capacity" in run("list"), "Restored producer refused")
        admin("ln", "--", root / NATIVE, root / "alias")
        refused()
        admin("unlink", "--", root / "alias")
        admin("install", "-m", "0755", "--", bundle / NATIVE, root / EXTERNAL)
        refused()
        print("Installed Linux approval, composition, receipt and replacement controls passed")
    finally:
        if target.exists():
            target.unlink()
        if target.parent.exists():
            admin("rmdir", "--", target.parent)
        admin("rm", "-f", "--", host, root / NATIVE, root / EXTERNAL, approval, root / "alias",
              root / "original")
        admin("rmdir", "--", root)


if __name__ == "__main__":
    main()
