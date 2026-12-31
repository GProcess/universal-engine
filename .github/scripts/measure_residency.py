"""Release-only observations for foreground ownership and explicit recovery."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
import threading
import time

from probe_two_hosts import CASES, check_result, complete, receipt, require, summarize

clock = time.perf_counter_ns
READY = "Host foreground: ready\n"
CHECK = "Host check: OK\n"
STOPPED = "Host foreground: stopped\n"


def distribution(name, values):
    receipt(f"{name} n={len(values)} min={min(values)} median={statistics.median(values)} "
            f"max={max(values)}")


def run(command, code=0, error="", data=None):
    child = subprocess.run(command, input=data, capture_output=True, text=True, timeout=15)
    require(child.returncode == code and child.stderr == error, "Unexpected exit or diagnostic")
    return child.stdout


@contextmanager
def process(command):
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True) as child:
        # A guard against a missing readiness/reply, never a success condition.
        timer = threading.Timer(60, child.kill)
        timer.start()
        try:
            require(child.stdout.readline(128) == READY, "Missing readiness")
            yield child
        finally:
            timer.cancel()
            timer.join()
            if child.poll() is None:
                child.kill()
            child.wait(timeout=10)
    require(child.stdin.closed and child.stdout.closed and child.stderr.closed
            and not timer.is_alive(), "Residual pipe or timer")


def requests(child, count):
    for _ in range(count):
        child.stdin.write("check\n")
        child.stdin.flush()
        require(child.stdout.readline(128) == CHECK, "Incorrect resident response")


def stop(child, command):
    child.stdin.write(command + "\n")
    child.stdin.flush()
    require(child.stdout.readline(128) == STOPPED and child.wait(timeout=10) == 0
            and not child.stdout.read(1) and not child.stderr.read(1), "Incomplete termination")


def timing(host):
    for count in (1, 64, 1024):
        pairs = []
        for iteration in range(4):
            row = {}
            for resident in ((False, True) if iteration % 2 == 0 else (True, False)):
                start = clock()
                if not resident:
                    for _ in range(count):
                        require(run([host, "check"]) == CHECK, "Incorrect standalone response")
                    row["fresh"] = clock() - start
                    continue
                with process([host, "foreground"]) as child:
                    ready = clock()
                    requests(child, 1)
                    first = clock()
                    requests(child, count - 1)
                    done = clock()
                    stop(child, "drain")
                    end = clock()
                row.update(ready=ready-start, first=first-ready, remaining=done-first,
                           drain=end-done, resident=end-start)
            row["resident_minus_fresh"] = row["resident"] - row["fresh"]
            pairs.append(row)
        for key in pairs[0]:
            distribution(f"checks={count} {key}_ns", [pair[key] for pair in pairs])


def snapshot(pid):
    if sys.platform == "win32":
        # Get-Process reads only the selected, still-owned process.
        script = ("$ErrorActionPreference='Stop'; $p=Get-Process -Id " + str(pid) + "; "
                  "@($p.TotalProcessorTime.Ticks, $p.WorkingSet64, $p.PrivateMemorySize64, "
                  "$p.PeakWorkingSet64, $p.Threads.Count, $p.HandleCount) | ConvertTo-Json -Compress")
        ticks, rss, private, peak, threads, handles = json.loads(run(
            ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", script]))
        return dict(cpu_ns=ticks*100, rss=rss, private=private, peak_rss=peak,
                    threads=threads, handles=handles)
    root = Path("/proc") / str(pid)
    status = dict(line.split(":", 1) for line in (root / "status").read_text().splitlines())
    fields = (root / "stat").read_text().rsplit(")", 1)[1].split()
    cpu = (int(fields[11]) + int(fields[12])) * 10**9 // os.sysconf("SC_CLK_TCK")
    memory = dict(re.findall(r"^(Private_(?:Clean|Dirty)):\s+(\d+) kB$",
                             (root / "smaps_rollup").read_text(), re.MULTILINE))
    return dict(cpu_ns=cpu, rss=int(status["VmRSS"].split()[0])*1024,
                private=(int(memory["Private_Clean"])+int(memory["Private_Dirty"]))*1024,
                peak_rss=int(status["VmHWM"].split()[0])*1024, threads=int(status["Threads"]),
                handles=len(list((root / "fd").iterdir())),
                voluntary_switches=int(status["voluntary_ctxt_switches"]))


def resources(host):
    # The control blocks on the same pipes, with no engine loaded.
    harness = [sys.executable, "-I", "-c",
               "import sys; print('Host foreground: ready', flush=True); "
               "input(); print('Host foreground: stopped')"]
    for cycle in range(3):
        for control in ((True, False) if cycle % 2 == 0 else (False, True)):
            with process(harness if control else [host, "foreground"]) as child:
                initial = snapshot(child.pid)
                start = clock()
                time.sleep(0.25)
                idle = snapshot(child.pid)
                elapsed = clock() - start
                if not control:
                    requests(child, 1024)
                active = snapshot(child.pid)
                before_stop = clock()
                stop(child, "stop")
                stop_ns = clock() - before_stop
                require(all(s["threads"] > 0 and s["handles"] > 0 for s in (initial, idle, active))
                        and initial["cpu_ns"] <= idle["cpu_ns"] <= active["cpu_ns"],
                        "Invalid process observation")
                receipt(f"cycle={cycle} harness={control} idle_window_ns={elapsed} "
                        f"idle_cpu_ns={idle['cpu_ns']-initial['cpu_ns']} "
                        f"work_cpu_ns={active['cpu_ns']-idle['cpu_ns']} "
                        f"stop_ns={stop_ns} initial={initial} idle={idle} final={active} exit=0")
    # Refusals must not echo any portion of the private input.
    with tempfile.TemporaryDirectory() as directory:
        missing = Path(directory) / "missing-private-config"
        for _ in range(8):
            require(run([host, "foreground"], 1, "Error: foreground input refused.\n",
                        "private-input\n") == READY, "Foreground input disclosure")
            require(run([host, "foreground", "--config", missing],
                        1, "Error: configuration refused.\n") == "", "Startup disclosure")
        require(not list(missing.parent.iterdir()), "Residual startup files")
    receipt("three resident restarts, eight rejected inputs and eight startup refusals verified")


def storage(host, probe):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        rows = [list(map(int, line.split())) for line in run([probe, root, "measure"]).splitlines()]
        fields = ("resume", "encode_control", "validate", "execute", "encode_create",
                  "write", "flush_close", "replace", "sync", "readback", "inspect")
        require(len(rows) == 8 and all(len(row) == len(fields) and min(row) >= 0 for row in rows),
                "Incomplete checkpoint measurements")
        for field, column in zip(fields, zip(*rows)):
            distribution(f"checkpoint {field}_ns", column)
        record = root / "progress.bin"
        saved = record.read_bytes()
        require(len(saved) == 40, "Invalid progress size")
        recovery = []
        for _ in range(5):
            start = clock()
            result = run([host, "checkpoint", "inspect", root])
            recovery.append(clock() - start)
            require(result == "Checkpoint schema=2 next=8 total=8 generation=9\n",
                    "Incorrect recovered checkpoint")
            require(run([host, "checkpoint", "resume", root, "8"], 1,
                        "Error: checkpoint refused.\n") == "" and record.read_bytes() == saved,
                    "Stale generation changed progress")
        distribution("checkpoint fresh_inspect_ns", recovery)


def loopback(binary):
    samples = []
    for case in CASES:
        with tempfile.TemporaryDirectory() as directory:
            args = [directory, "measure-" + case]
            with subprocess.Popen([binary, "server", *args], stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE) as server:
                try:
                    line = run([binary, "client", *args])
                    samples.append(check_result("client", case, line.strip()))
                    check_result("server", case, complete(server, "server", case))
                finally:
                    if server.poll() is None:
                        server.kill()
    summarize("loopback", samples)


def main(build):
    suffix = ".exe" if sys.platform == "win32" else ""
    host = build / ("universal-engine-host" + suffix)
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    require("CMAKE_BUILD_TYPE:STRING=Release\n" in cache
            and "CMAKE_INTERPROCEDURAL_OPTIMIZATION:BOOL=OFF\n" in cache,
            "Expected Release without IPO")
    receipt("Release IPO=OFF timer=perf_counter_ns platform=" + sys.platform)
    timing(host)
    resources(host)
    storage(host, build / ("ue_host_checkpoint_tests" + suffix))
    loopback(build / ("ue_remote_instance_tests" + suffix))


if __name__ == "__main__":
    try:
        main(Path(sys.argv[1]).resolve(strict=True))
    except Exception as error:
        import traceback
        receipt("resource observation failed: " + type(error).__name__ + " at line "
                + str(traceback.extract_tb(error.__traceback__)[-1].lineno))
        sys.exit(1)
