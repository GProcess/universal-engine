"""Independent wire oracle for the optional application deployment. No UE imports."""
import base64
import copy
import json
from collections import Counter
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from statistics import median
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[2] / "examples/interop"
VERSION = struct.pack(">III", 1, 0, 0)
HOST = Path(sys.argv[1]).resolve(strict=True)
INSTALLED = sys.argv[2:] == ["--installed"]
if INSTALLED:
    ROOT = HOST.parent.parent / "examples"
CALLS = Counter()
PROFILE = ["--profile", "sample.applications"]


def require(condition):
    if not condition:
        raise ValueError("Application contract mismatch")


def frame(identity, representation, payload):
    semantic = identity.encode()
    rep = representation.encode()
    body = struct.pack(">HH", len(semantic), len(rep)) + VERSION * 2 + semantic + rep + payload
    wire = struct.pack(">4sHHI", b"UEBF", 1, 0, len(body)) + body
    return base64.b64encode(wire).decode()


def expected(rows):
    totals = {}
    for key, value in rows:
        totals[key] = totals.get(key, 0) + value
    payload = struct.pack(">H", len(totals))
    for key, value in totals.items():
        raw = key.encode()
        payload += bytes([len(raw)]) + raw + struct.pack(">Q", value)
    return frame("sample.grouped", "ue.interop.keyed_u64", payload)


def run(command, *args, success=True):
    CALLS[command] += 1
    process = subprocess.run([HOST, command, *PROFILE, *args], capture_output=True, timeout=30)
    require(process.returncode == (0 if success else 1) and not process.stderr)
    raw = process.stdout
    require(len(raw) <= 16384 and raw.endswith(b"\n") and b"private-marker" not in raw)
    result = json.loads(raw)
    require(result["schema"] == 3 and result["ok"] is success)
    if not success:
        require(result["outputs"] is None)
    return result


def passive(result):
    require(not result["native_code_may_have_run"] and not result["external_code_may_have_run"])
    require(result["native_calls"] == result["completed_leaves"] == 0)


def exercise(directory, domain, reference):
    plan = ROOT / (domain + "-plan.json")
    request = ROOT / (domain + "-request.json")
    template = json.loads(request.read_bytes())
    original = json.loads(plan.read_bytes())
    selector = "sample." + domain
    require(template["inputs"]["input"]["value"] ==
            frame(selector, "ue.boundary.bytes", (ROOT / (domain + ".tsv")).read_bytes()))
    passive(run("validate", "--plan", plan))

    def compose(data=None, rows=None, failure=None, changed=None, identity=selector):
        document = copy.deepcopy(template)
        path = request
        selected = plan
        if data is not None:
            document["inputs"]["input"]["value"] = frame(identity, "ue.boundary.bytes", data)
            path = directory / "request.json"
            path.write_text(json.dumps(document), encoding="utf-8")
        if changed is not None:
            selected = directory / "plan.json"
            selected.write_text(json.dumps(changed), encoding="utf-8")
        result = run("compose", "--plan", selected, "--request", path, "--outcome-schema", "3",
                     success=failure is None)
        if failure == "passive":
            passive(result)
            return
        require(result["cleanup"] == "complete" and result["native_calls"] == 1)
        external = result["external"]
        require(external["indeterminate"] == 0)
        if failure is not None:
            require(result["completed_leaves"] == failure)
            require(external["confirmed_success"] == int(failure == 3))
            require(external["confirmed_failure"] == int(failure >= 2))
            return
        require(result["completed_leaves"] == 4 and external["confirmed_success"] == 2)
        require(result["outputs"] == {"output": {"type": "uebf_base64", "value": expected(rows)}})

    compose(rows=reference)
    if INSTALLED:
        return
    compose(b"", [])
    for raw in [b"\xff", b"\xef\xbb\xbftext", b"a\0b", b"\n", b"a\nb\r\n", b"a\r", b"x\n"*129]:
        compose(raw, failure=0)
    compose(b"x" * 8193, failure="passive")
    other = "logs" if domain == "measurements" else "measurements"
    compose(b"", failure="passive", identity="sample." + other)
    swapped = json.loads((ROOT / (other + "-plan.json")).read_bytes())
    swapped["plan"] = original["plan"]
    compose(b"", failure="passive", changed=swapped, identity="sample." + other)

    # Every valid prefix is dangerous even when all remaining identities match.
    for length in (1, 2, 3):
        truncated = copy.deepcopy(original)
        definition = truncated["definitions"][0]
        del definition["nodes"][length:]
        definition["outputs"]["output"]["node"] = definition["nodes"][-1]["name"]
        compose(changed=truncated, failure="passive")
    first = original["definitions"][0]["nodes"][0]
    single = {k: first[k] for k in ("route", "contribution", "contract")}
    single.update({k: template[k] for k in ("schema", "inputs", "timeout_ms")})
    path = directory / "invoke.json"
    path.write_text(json.dumps(single), encoding="utf-8")
    denied = run("invoke", "--request", path, "--outcome-schema", "3", success=False)
    require(denied["code"] == "denied")
    passive(denied)

    if domain == "measurements":
        compose(b"B\t3\tms\r\nA\t0\tms\r\nB\t8\tms", [("B", 3), ("A", 0), ("B", 8)])
        rows = [(str(i).zfill(32), 2**64 - 1) for i in range(128)]
        compose("".join(f"{k}\t{v}\tms\n" for k, v in rows).encode(), rows)
        compose(b"A\t18446744073709551615\tms\nA\t1\tms", failure=3)
        for raw in [b"A\t1\tms\nB\t3\ts", b"a"*33+b"\t2\tms", b"A\t-1\tms",
                    b"A\t18446744073709551616\tms", b"A\t01\tms", b"A\t1\tms\t"]:
            compose(raw, failure=2)
    else:
        compose(b"DEBUG\tprivate-marker\nINFO\tother", [("DEBUG", 1), ("INFO", 1)])
        compose(b"WARN\t" + b"x"*8187, [("WARN", 1)])
        compose(b"ERROR\tx\n"*128, [("ERROR", 1)]*128)
        for raw in [b"FATAL\tprivate-marker", b"ERROR\t", b"WARN\tx\tprivate-marker"]:
            compose(raw, failure=2)


def process_sample(arguments):
    if sys.platform == "win32":
        import ctypes
        from ctypes.wintypes import HANDLE, FILETIME
    else:
        import resource

        def cpu():
            usage = resource.getrusage(resource.RUSAGE_CHILDREN)
            return round((usage.ru_utime + usage.ru_stime) * 1e9)

        before = cpu()

    start = perf_counter_ns()
    with subprocess.Popen([HOST, *arguments], stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        raw, error = process.communicate(timeout=30)
        wall = perf_counter_ns() - start
        require(not error and process.returncode == 0)
        if sys.platform == "win32":
            times = [FILETIME() for _ in range(4)]
            require(ctypes.windll.kernel32.GetProcessTimes(
                HANDLE(int(process._handle)), *(ctypes.byref(t) for t in times)))
            spent = 100 * sum((t.dwHighDateTime << 32) + t.dwLowDateTime for t in times[2:])
        else:
            spent = cpu() - before
    result = json.loads(raw)
    require(result["schema"] == 3 and result["ok"])
    return result, wall, spent


def journeys(directory, domain):
    plan = ROOT / (domain + "-plan.json")
    request = json.loads((ROOT / (domain + "-request.json")).read_bytes())
    path = directory / (domain + ".json")
    target = directory / "private-marker"
    target.write_bytes(b"before")
    target.write_bytes(b"control")
    require(target.read_bytes() == b"control")
    path.write_text(json.dumps(dict(request, target=str(target))), encoding="utf-8")
    arguments = ["--plan", plan, "--request", path, "--outcome-schema", "3"]
    inventory = set(directory.iterdir())
    refused = run("compose", *arguments, success=False)
    passive(refused)
    require(target.read_bytes() == b"control" and set(directory.iterdir()) == inventory)

    if domain == "measurements":
        rows = [(str(i % 64), 12) for i in range(128)]
        data = "".join(f"{key}\t12\tms\n" for key, _ in rows)
    else:
        rows = [("WARN" if i % 2 else "ERROR", 1) for i in range(128)]
        data = "".join(f"{key}\tevent\n" for key, _ in rows)
    request["inputs"]["input"]["value"] = frame("sample." + domain, "ue.boundary.bytes", data.encode())
    path.write_text(json.dumps(request), encoding="utf-8")
    answer = expected(rows)
    (directory / (domain + ".bin")).write_bytes(base64.b64decode(answer))
    samples = [[], [], [], []]
    for i in range(16):
        for mixed in (i % 2, 1 - i % 2):
            command = ["compose", *PROFILE, *arguments] if mixed else ["validate", *PROFILE, "--plan", plan]
            result, wall, cpu = process_sample(command)
            if mixed:
                require(result["outputs"] == {"output": {"type": "uebf_base64", "value": answer}})
                require(result["cleanup"] == "complete" and result["completed_leaves"] == 4)
            else:
                passive(result)
            if i:
                samples[2*mixed].append(wall)
                samples[2*mixed+1].append(cpu)
    scope = "host" if sys.platform == "win32" else "host+waited children"
    print(domain, "15 CLI pairs, median ns validate wall/CPU, compose wall/CPU", scope,
          *map(median, samples), flush=True)


with tempfile.TemporaryDirectory() as temp:
    exercise(Path(temp), "measurements", [("A", 12), ("B", 3), ("A", 8)])
    exercise(Path(temp), "logs", [("WARN", 1), ("ERROR", 1), ("WARN", 1)])
    if len(sys.argv) == 3 and not INSTALLED:
        for application in ("measurements", "logs"):
            journeys(Path(temp), application)
        subprocess.run([sys.argv[2], ROOT, temp], timeout=120, check=True)
if INSTALLED:
    require(CALLS == {"validate": 2, "compose": 2})
    print("Both installed applications passed exact wire checks", dict(CALLS))
    sys.exit(0)
print("Both saved applications passed exact wire, limits, refusal, redaction and cleanup checks",
      dict(CALLS))
