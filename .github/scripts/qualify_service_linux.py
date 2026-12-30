#!/usr/bin/env python3
"""Real systemd trial on an authorized disposable GitHub-hosted Linux runner."""
import grp
import hashlib
import json
import os
from pathlib import Path
import pwd
import re
import subprocess
import sys
import tempfile
import time

NAME = "universal-engine"
UNIT = "universal-engine-task113.service"
UNIT_PATH = Path("/run/systemd/system") / UNIT
PROPERTIES = ("LoadState", "ActiveState", "SubState", "Result", "ExecMainCode",
              "ExecMainStatus", "MainPID", "StatusText", "User", "Group", "UnitFileState",
              "InvocationID")


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def run(*args, check=True, timeout=25):
    result = subprocess.run([str(x) for x in args], capture_output=True, text=True,
                            timeout=timeout)
    if check and result.returncode:
        raise RuntimeError(f"{args[0]} failed ({result.returncode}): {result.stderr.strip()}")
    return result


def root(*args, **kwargs):
    return run("sudo", "-n", *args, **kwargs)


def manager(*args, **kwargs):
    return root("systemctl", "--no-pager", *args, **kwargs)


def status():
    result = manager("show", UNIT, *[f"--property={p}" for p in PROPERTIES], check=False)
    values = dict(line.split("=", 1) for line in result.stdout.splitlines() if "=" in line)
    require("LoadState" in values, "No actual systemd unit status")
    return values


def account_absent():
    try:
        pwd.getpwnam(NAME)
    except KeyError:
        return True
    return False


def group_absent():
    try:
        grp.getgrnam(NAME)
    except KeyError:
        return True
    return False


def proc_start(pid):
    try:
        # Field 22, after the parenthesized comm and fields 3 onward.
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19]
    except FileNotFoundError:
        return None


def wait_gone(identity):
    pid, started = identity
    deadline = time.monotonic() + 8
    while proc_start(pid) == started and time.monotonic() < deadline:
        time.sleep(0.1)
    require(proc_start(pid) != started, "Test service process still exists")


def receipt(invocation, expected):
    require(re.fullmatch(r"[a-f0-9]{32}", invocation or "")
            and invocation != "0" * 32, "Missing systemd invocation identity")
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        result = root("journalctl", "--no-pager", "-o", "json",
                      "_SYSTEMD_INVOCATION_ID=" + invocation)
        entries = [json.loads(line) for line in result.stdout.splitlines() if line]
        if any(entry.get("MESSAGE") == expected for entry in entries):
            print(f"systemd: invocation={invocation} {expected}", flush=True)
            return
        time.sleep(0.1)
    raise RuntimeError("Missing native manager stop receipt: " + expected)


def observe(directory, uid, gid):
    state = status()
    require(state.get("ActiveState") == "active" and state.get("SubState") == "running"
            and state.get("StatusText") == "Ready" and state.get("User") == NAME
            and state.get("Group") == NAME and state.get("UnitFileState") == "static",
            f"Missing real readiness or unexpected manager configuration: {state}")
    pid = int(state["MainPID"])
    require(pid > 1, "Invalid manager PID")
    started = proc_start(pid)
    require(started is not None, "Manager process absent")
    require(root("readlink", f"/proc/{pid}/exe").stdout.strip() == str(directory / "host"),
            "Unexpected running executable")
    fields = dict(line.split(":", 1) for line in
                  Path(f"/proc/{pid}/status").read_text().splitlines() if ":" in line)
    require([int(v) for v in fields["Uid"].split()] == [uid] * 4
            and [int(v) for v in fields["Gid"].split()] == [gid] * 4
            and set(map(int, fields["Groups"].split())) <= {gid}
            and uid != 0 and gid != 0 and fields["NoNewPrivs"].strip() == "1"
            and all(int(fields[key].strip(), 16) == 0 for key in
                    ("CapInh", "CapPrm", "CapEff", "CapBnd", "CapAmb")),
            "Actual Linux process identity or capability policy mismatch")
    ticks = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    print(json.dumps({"manager": "systemd", "state": "running", "pid": pid,
                      "uid": uid, "gid": gid, "no_new_privs": True, "capabilities": 0,
                      "threads": int(fields["Threads"]), "rss_kib": fields["VmRSS"].strip(),
                      "cpu_ticks": int(ticks[11]) + int(ticks[12]),
                      "start_ticks": started}), flush=True)
    require(proc_start(pid) == started, "Service changed during observation")
    invocation = state.get("InvocationID", "")
    require(re.fullmatch(r"[a-f0-9]{32}", invocation) and invocation != "0" * 32,
            "Missing invocation ID")
    return (pid, started), invocation


def failed_start():
    result = manager("start", UNIT, check=False)
    state = status()
    require(result.returncode != 0 and state.get("ActiveState") == "failed"
            and state.get("Result") == "exit-code" and state.get("ExecMainCode") == "1"
            and state.get("ExecMainStatus") == "1" and state.get("MainPID") == "0",
            f"Expected explicit startup failure: {state}")
    receipt(state.get("InvocationID"), "UE-Task113 stop result=exit-code code=exited status=1")
    print("systemd: startup refused; exit=1; no remaining main PID", flush=True)
    manager("reset-failed", UNIT)


def main():
    require(sys.platform == "linux" and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and os.environ.get("GITHUB_REPOSITORY") == "GProcess/universal-engine"
            and os.getuid() != 0, "Outside authorized disposable hosted runner")
    require(len(sys.argv) == 2, "Supply the exact built host executable")
    revision = run("git", "rev-parse", "HEAD").stdout.strip()
    require(revision == os.environ.get("GITHUB_SHA"), "Unexpected checkout")
    binary = Path(sys.argv[1]).resolve(strict=True)
    digest = hashlib.sha256(binary.read_bytes()).hexdigest()
    require(binary.is_file() and os.access(binary, os.X_OK), "Missing built host")
    root("true")
    require(Path("/proc/1/comm").read_text().strip() == "systemd", "No actual systemd PID 1")
    require(status()["LoadState"] == "not-found" and not UNIT_PATH.exists()
            and not UNIT_PATH.is_symlink() and account_absent() and group_absent(),
            "Conflicting service, account or group; refusing to overwrite")

    directory = None
    uid = None
    owns_group = owns_user = owns_unit = False
    identities = []
    with tempfile.TemporaryDirectory(prefix="ue-service-fixture-") as scratch:
        local = Path(scratch)
        try:
            candidate = root("mktemp", "-d", "/opt/ue-task113.XXXXXXXX").stdout.strip()
            require(re.fullmatch(r"/opt/ue-task113\.[A-Za-z0-9]{8}", candidate),
                    "Unexpected temporary directory")
            directory = Path(candidate)
            root("chmod", "0755", directory)
            root("groupadd", "--system", NAME)
            owns_group = True
            root("useradd", "--system", "--gid", NAME, "--no-create-home",
                 "--home-dir", "/nonexistent", "--shell", "/usr/sbin/nologin", NAME)
            owns_user = True
            account = pwd.getpwnam(NAME)
            uid, gid = account.pw_uid, account.pw_gid
            require(uid != 0 and gid != 0 and grp.getgrnam(NAME).gr_gid == gid,
                    "Unexpected dedicated identity")
            root("install", "-o", "root", "-g", "root", "-m", "0755", binary, directory / "host")
            require(hashlib.sha256((directory / "host").read_bytes()).hexdigest() == digest,
                    "Staged host digest mismatch")
            for name, value in (("valid.json", '{"schema":1}'),
                                ("invalid.json", '{"schema":1,"unknown":true}')):
                (local / name).write_text(value, encoding="utf-8")
                root("install", "-o", "root", "-g", "root", "-m", "0644",
                     local / name, directory / name)

            def configure(config, user=NAME, group=NAME):
                nonlocal owns_unit
                (local / UNIT).write_text(
                    "[Unit]\nDescription=Universal Engine disposable Task 113 trial\n"
                    "[Service]\nType=notify\nNotifyAccess=main\n"
                    f"User={user}\nGroup={group}\n"
                    f"ExecStart={directory}/host service --config {directory}/{config}\n"
                    "NoNewPrivileges=yes\nCapabilityBoundingSet=\nAmbientCapabilities=\n"
                    "RestrictAddressFamilies=AF_UNIX\nProtectSystem=strict\nProtectHome=yes\n"
                    "PrivateTmp=yes\nPrivateDevices=yes\nUMask=0077\nRestart=no\n"
                    "TimeoutStartSec=10s\nTimeoutStopSec=10s\nKillMode=control-group\n"
                    "StandardOutput=journal\nStandardError=journal\n"
                    'ExecStopPost=/usr/bin/printf "UE-Task113 stop result=%%s code=%%s status=%%s\\n" '
                    "$SERVICE_RESULT $EXIT_CODE $EXIT_STATUS\n",
                    encoding="utf-8")
                root("install", "-o", "root", "-g", "root", "-m", "0644",
                     local / UNIT, UNIT_PATH)
                owns_unit = True
                manager("daemon-reload")

            configure("valid.json")
            print(f"systemd qualification: revision={revision} host_sha256={digest}", flush=True)
            manager("start", UNIT)
            first, invocation1 = observe(directory, uid, gid)
            identities.append(first)
            time.sleep(1)  # Idle sample interval, not a readiness oracle.
            require(observe(directory, uid, gid) == (first, invocation1), "Idle process changed")
            manager("restart", UNIT)
            second, invocation2 = observe(directory, uid, gid)
            identities.append(second)
            require(first != second and invocation1 != invocation2,
                    "Restart did not create a fresh process")
            wait_gone(first)
            receipt(invocation1, "UE-Task113 stop result=success code=exited status=0")
            manager("stop", UNIT)
            stopped = status()
            require(stopped.get("ActiveState") == "inactive" and stopped.get("Result") == "success"
                    and stopped.get("MainPID") == "0", f"Unconfirmed stop: {stopped}")
            wait_gone(second)
            receipt(invocation2, "UE-Task113 stop result=success code=exited status=0")
            print("systemd: restart and cooperative stop confirmed", flush=True)

            configure("invalid.json")
            failed_start()
            wrong = pwd.getpwnam("nobody")
            require(wrong.pw_uid != uid and wrong.pw_uid != 0, "Invalid negative identity")
            wrong_group = grp.getgrgid(wrong.pw_gid).gr_name
            require(re.fullmatch(r"[a-zA-Z0-9_-]+", wrong_group), "Invalid fixture group")
            configure("valid.json", "nobody", wrong_group)
            failed_start()
        finally:
            errors = []

            def cleanup(action):
                try:
                    action()
                except Exception as exc:
                    errors.append(str(exc))

            def reset_if_failed():
                if status().get("ActiveState") == "failed":
                    manager("reset-failed", UNIT)

            if owns_unit:
                cleanup(lambda: manager("stop", UNIT))
                cleanup(reset_if_failed)
                cleanup(lambda: root("rm", "--", UNIT_PATH))
                cleanup(lambda: manager("daemon-reload"))
                cleanup(lambda: require(status()["LoadState"] == "not-found"
                                        and not UNIT_PATH.exists(), "Residual service"))
            for identity in identities:
                cleanup(lambda identity=identity: wait_gone(identity))
            if owns_user:
                cleanup(lambda: require(uid is not None and
                                        root("pgrep", "-u", str(uid), check=False).returncode == 1,
                                        "Residual process for the dedicated account"))
                cleanup(lambda: root("userdel", NAME))
            if owns_group and not group_absent():
                cleanup(lambda: root("groupdel", NAME))
            if directory is not None:
                # The exact root-owned directory was created by this trial.
                cleanup(lambda: root("rm", "-rf", "--", directory))
                cleanup(lambda: require(not directory.exists(), "Residual staging directory"))
            cleanup(lambda: require(account_absent() and group_absent(), "Residual identity"))
            require(not errors, "Incomplete cleanup: " + "; ".join(errors))
            print("systemd: test-owned registration, processes, identity and files removed",
                  flush=True)
    print("SV-113 Linux real-manager qualification passed", flush=True)


if __name__ == "__main__":
    main()
