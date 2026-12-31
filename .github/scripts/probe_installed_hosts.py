"""Task 118 installed SDK qualification with identity and recovery controls."""
import base64
from contextlib import ExitStack, contextmanager
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import platform
import re
import secrets
import socket
import subprocess
import sys
import tempfile
import threading
import time
import traceback
import uuid
import zlib

IMAGE = "https://releases.ubuntu.com/24.04.5/ubuntu-24.04.5-wsl-amd64.wsl"
# Ubuntu 24.04.5 SHA256SUMS and Microsoft's WSL DistributionInfo.json agree.
DIGEST = "bb415d824822c4b878125729af451a5d18fb13d1cf5cbed9a7393ad64ac6039e"
NETWORKS = tuple(map(ipaddress.IPv4Network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))


class Refusal(Exception):
    pass


def require(condition, reason):
    if not condition:
        raise Refusal(reason)


def receipt(message):
    print("IQ-118 " + message, flush=True)


def validate_link(host, guest, prefix):
    require(type(host) is str and type(guest) is str and type(prefix) is int,
            "Invalid interface metadata")
    network = ipaddress.IPv4Interface(f"{guest}/{prefix}").network
    addresses = (ipaddress.IPv4Address(host), ipaddress.IPv4Address(guest))
    require(any(network.subnet_of(block) for block in NETWORKS)
            and addresses[0] != addresses[1]
            and all(a in network and a not in (network.network_address,
                                               network.broadcast_address) for a in addresses),
            "Expected two distinct private endpoints on one link")


# Only the trusted orchestration channel carries public descriptors.
# Each SDK process generates its own credentials and owns its private key.
CASES = ("good", "wrong-pin", "wrong-trust", "stale", "version", "no-grant",
         "revoked", "quota", "invocation-denial", "good", "disconnect", "restart", "idle", "good",
         "cancel", "partition", "idle", "good")
GUEST_LIMIT = 16 * 1024 * 1024
PUBLIC_LIMIT = 98 + 16384


def guest_path():
    return Path(os.environ["RUNNER_TEMP"]) / "ue118-linux"


def consumer_binary(compiler):
    base = "windows" if compiler == "msvc" else "linux"
    suffix = ".exe" if compiler == "msvc" else ""
    return (Path("build") / f"{base}-sdk-consumer/consumer/ue-sdk-archive-test-Release-sdk"
            / "consumer-build" / ("ue-remote-instance-consumer" + suffix)).resolve(strict=True)


def stage():
    from windows_distribution import DIGEST, META, json_bytes
    from linux_distribution import metadata
    from qualify_installed_migration import VERSION

    require(sys.platform == "linux" and "GH_TOKEN" not in os.environ,
            "Invalid installed Linux staging context")
    revision = os.environ["GITHUB_SHA"]
    stage_id = os.environ["STAGE_ID"]
    stage_digest = os.environ["STAGE_DIGEST"].removeprefix("sha256:")
    require(stage_id.isdecimal() and DIGEST.fullmatch(stage_digest), "Missing SDK stage identity")
    prefix = Path("build/linux-sdk-consumer/original-installation")
    require(metadata((prefix / META).read_bytes(), revision, "gcc")["version"] == VERSION,
            "Wrong installed Linux SDK version")
    binary = consumer_binary("gcc").read_bytes()
    require(binary.startswith(b"\x7fELF") and 0 < len(binary) <= GUEST_LIMIT,
            "Invalid independently built Linux SDK consumer")
    proof = dict(revision=revision, run=os.environ["GITHUB_RUN_ID"],
                 attempt=os.environ["GITHUB_RUN_ATTEMPT"], stage=int(stage_id),
                 stage_sha256=stage_digest, binary_sha256=hashlib.sha256(binary).hexdigest())
    destination = Path("build/task118-installed-linux-sdk")
    destination.mkdir(exist_ok=False)
    (destination / "ue-remote-instance-consumer").write_bytes(binary)
    (destination / "receipt.json").write_bytes(json_bytes(proof))
    receipt("installed guest receipt: " + json_bytes(proof).decode().strip())


def fetch():
    from provider_receipt import complete_list, data, request
    from reuse_qualification import logs
    from windows_distribution import DIGEST, json_bytes, read_zip

    require(os.environ["UE_LINUX_CONSUMERS_RESULT"] == "success", "Missing Linux consumer qualification")
    run_id, attempt, revision = (os.environ[name] for name in
                                 ("GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT", "GITHUB_SHA"))
    stage_id = os.environ["UE_LINUX_STAGE_ID"]
    stage_digest = os.environ["UE_LINUX_STAGE_DIGEST"].removeprefix("sha256:")
    require(stage_id.isdecimal() and DIGEST.fullmatch(stage_digest), "Missing SDK stage identity")
    prefix = "/repos/GProcess/universal-engine/actions"
    rows = complete_list(data(f"{prefix}/runs/{run_id}/artifacts?per_page=100"), "artifacts")
    selected = [a for a in rows if a["name"] == "task118-installed-linux-sdk-" + attempt]
    require(len(selected) == 1, "Missing or duplicate installed Linux artifact")
    record = selected[0]
    artifact = str(record["id"])
    digest = record["digest"].removeprefix("sha256:")
    require(artifact.isdecimal() and DIGEST.fullmatch(digest)
            and not record["expired"], "Invalid Linux artifact identity")
    exact = data(f"{prefix}/artifacts/{artifact}")
    require(str(exact["id"]) == artifact and exact["name"] == record["name"]
            and exact["digest"] == record["digest"] and not exact["expired"]
            and exact["size_in_bytes"] == record["size_in_bytes"]
            and str(exact["workflow_run"]["id"]) == run_id
            and exact["workflow_run"]["head_repository_id"] == exact["workflow_run"]["repository_id"],
            "Wrong installed Linux producer")
    with request(f"{prefix}/artifacts/{artifact}/zip") as response:
        require(response.geturl().startswith("https://"), "Non-HTTPS provider storage")
        payload = response.read(GUEST_LIMIT + 1)
    require(len(payload) == record["size_in_bytes"] <= GUEST_LIMIT
            and hashlib.sha256(payload).hexdigest() == digest, "Wrong Linux artifact")
    files = read_zip(payload)
    require(set(files) == {"ue-remote-instance-consumer", "receipt.json"},
            "Unexpected installed guest inventory")
    binary = files["ue-remote-instance-consumer"]
    require(binary.startswith(b"\x7fELF") and 0 < len(binary) <= GUEST_LIMIT, "Invalid guest executable")
    proof = dict(revision=revision, run=run_id, attempt=attempt, stage=int(stage_id),
                 stage_sha256=stage_digest, binary_sha256=hashlib.sha256(binary).hexdigest())
    require(files["receipt.json"] == json_bytes(proof), "Wrong installed guest receipt")
    jobs = complete_list(data(f"{prefix}/runs/{run_id}/attempts/{attempt}/jobs?per_page=100"), "jobs")
    selected = [j for j in jobs if j["name"] == "Distribution work / Linux / GCC / sdk"]
    require(len(selected) == 1 and selected[0]["status"] == "completed"
            and selected[0]["conclusion"] == "success", "Missing installed SDK producer job")
    steps = {step["name"]: step["conclusion"] for step in selected[0]["steps"]}
    require(all(steps.get(name) == "success" for name in
                ("Qualify staged SDK", "Stage installed Linux SDK peer", "Upload installed Linux SDK peer")),
            "Incomplete installed SDK producer")
    log = logs(f"{prefix}/jobs/{selected[0]['id']}/logs")
    expected = "IQ-118 installed guest receipt: " + json_bytes(proof).decode().strip()
    require(sum(line.endswith(expected) for line in log.splitlines()) == 1,
            "Missing exact installed Linux job receipt")
    with guest_path().open("xb") as output:
        output.write(binary)
    receipt(f"same_run_artifact={artifact} zip_sha256={digest} linux_sha256=" + proof["binary_sha256"])


def check_public(raw, role):
    port = int.from_bytes(raw[96:98], "big")
    require(98 < len(raw) <= PUBLIC_LIMIT and re.fullmatch(
                rb"-----BEGIN CERTIFICATE-----\r?\n[A-Za-z0-9+/=\r\n]+-----END CERTIFICATE-----\r?\n",
                raw[98:])
            and (port >= 1024 if role == "server" else port == 0),
            "Malformed public descriptor")
    return port


@contextmanager
def participant(binary, role, case, address):
    with tempfile.TemporaryDirectory(prefix="ue118-peer-") as directory:
        root = Path(directory)
        with subprocess.Popen([binary, "--two-host", role, root, case, address],
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, cwd=root) as child:
            try:
                limit = time.monotonic() + 15
                publication = root / role
                while not publication.exists():
                    require(child.poll() is None and time.monotonic() < limit,
                            "SDK participant failed before publication")
                    time.sleep(0.02)
                with publication.open("rb") as source:
                    raw = source.read(PUBLIC_LIMIT + 1)
                check_public(raw, role)
                yield child, root, raw
            finally:
                if child.poll() is None:
                    child.kill()
                child.wait(timeout=10)


def exchange(root, raw, role):
    other = "server" if role == "client" else "client"
    check_public(raw, other)
    temporary = root / "incoming"
    temporary.write_bytes(raw)
    temporary.rename(root / other)


def wait_marker(child, path, expected):
    limit = time.monotonic() + 15
    while not path.exists():
        require(child.poll() is None and time.monotonic() < limit, "Missing fault barrier")
        time.sleep(0.02)
    require(path.read_bytes() == expected and child.poll() is None, "Invalid fault barrier")


def release(root):
    with (root / "release.tmp").open("xb") as output:
        output.write(b"go\n")
    (root / "release.tmp").rename(root / "release")


def complete(child, root, role, case):
    if case == "restart" and role == "server":
        wait_marker(child, root / "effect", b"effect=1\n")
        child.kill()
        out, err = child.communicate(timeout=10)
        require(child.returncode != 0 and not out and not err
                and (root / "effect").read_bytes() == b"effect=1\n",
                "Server termination or independent effect observation failed")
        return "server restart terminated-after-effect effects=1"
    out, err = child.communicate(timeout=40)
    require(child.returncode == 0 and not err and len(out) <= 128,
            f"SDK {role} {case} failed, exit {child.returncode}")
    return out.decode("ascii").strip()


def check_result(role, case, result):
    # TLS may finish on the server before it observes the client refusal.
    tls = ("tls-refused", "session-refused") if role == "server" else ("tls-refused",)
    outcomes = {
        "wrong-pin": tls, "wrong-trust": tls, "stale": ("session-refused",),
        "version": ("session-refused",), "no-grant": ("not-dispatched",),
        "revoked": ("indeterminate",), "quota": ("confirmed-42-twice-then-refused",),
        "good": ("confirmed-42",), "invocation-denial": ("not-dispatched",),
        "disconnect": ("indeterminate",), "cancel": ("not-dispatched",),
        "idle": ("idle-no-request",),
        "restart": ("terminated-after-effect",) if role == "server" else ("indeterminate",),
        "partition": ("not-dispatched",) if role == "server" else
                     ("not-dispatched", "indeterminate"),
    }[case]
    expected = {"good": 1, "disconnect": 1, "restart": 1, "quota": 2}
    effects = expected.get(case, 0) if role == "server" else 0
    require(result in [f"{role} {case} {value} effects={effects}" for value in outcomes],
            "Unexpected SDK outcome or effect count")


def linux_sessions(host, guest):
    import resource

    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    with tempfile.TemporaryDirectory(prefix="ue118-linux-") as directory:
        binary = Path(directory) / "peer"
        size, digest = input().split()
        require(0 < int(size) <= GUEST_LIMIT, "Invalid guest binary size")
        print("ready", flush=True)
        data = sys.stdin.buffer.read(int(size))
        require(len(data) == int(size) and hashlib.sha256(data).hexdigest() == digest,
                "Guest digest mismatch")
        binary.write_bytes(data)
        binary.chmod(0o500)
        print(digest, flush=True)
        for role in ("client", "server"):
            for case in CASES:
                label = input()
                require(re.fullmatch("[0-9a-f]{32}", label), "Missing session label")
                address = host if role == "client" else guest
                with participant(binary, role, case, address) as (child, root, raw):
                    if role == "server":
                        check_linux_listener(child.pid, guest, check_public(raw, role))
                    print(base64.b64encode(raw).decode(), flush=True)
                    remote = base64.b64decode(input(), validate=True)
                    exchange(root, remote, role)
                    if case == "partition":
                        wait_marker(child, root / "ready", b"ready\n")
                        print("ready " + label, flush=True)
                        require(input() == "go " + label, "Wrong release label")
                        release(root)
                    result = complete(child, root, role, case)
                    check_result(role, case, result)
                    print(label, result, flush=True)
    print("complete", flush=True)


def check_linux_listener(pid, guest, port):
    local = socket.inet_aton(guest)[::-1].hex().upper() + f":{port:04X}"
    rows = [line.split() for line in Path("/proc/net/tcp").read_text().splitlines()[1:]]
    row, = [r for r in rows if r[1] == local and r[3] == "0A"]
    require(any(os.readlink(fd) == "socket:[" + row[9] + "]"
                for fd in Path(f"/proc/{pid}/fd").iterdir()), "Unowned Linux listener")


def linux_peer():
    import fcntl
    import struct

    require(os.geteuid() != 0 and "microsoft-standard-wsl2" in platform.release().lower(),
            "Expected unprivileged WSL 2 guest")
    routes = [line.split() for line in Path("/proc/net/route").read_text().splitlines()[1:]]
    route, = [r for r in routes if r[1] == "00000000" and int(r[3], 16) & 3 == 3]
    host = socket.inet_ntoa(struct.pack("<I", int(route[2], 16)))
    interface = struct.pack("256s", route[0].encode("ascii"))
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as control:
        def field(code):
            return socket.inet_ntoa(fcntl.ioctl(control, code, interface)[20:24])

        guest = field(0x8915)  # SIOCGIFADDR
        prefix = ipaddress.IPv4Network("0.0.0.0/" + field(0x891b)).prefixlen
    validate_link(host, guest, prefix)
    boot = uuid.UUID(Path("/proc/sys/kernel/random/boot_id").read_text().strip())
    print(json.dumps([host, guest, prefix, boot.hex, os.getpid(), platform.release()]), flush=True)
    linux_sessions(host, guest)


def run(stage, *args, timeout=45):
    result = subprocess.run(args, stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout)
    if result.returncode:
        # Never publish process output, paths, addresses or guest identifiers.
        codes = re.findall(rb"0x[0-9a-fA-F]{8}", (result.stdout + result.stderr).replace(b"\0", b""))
        code = (" " + codes[-1].decode()) if codes else ""
        raise Refusal(f"{stage} failed, exit {result.returncode}{code}")
    return result.stdout.strip()


def powershell(stage, script):
    return run(stage, "powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
               "$ErrorActionPreference='Stop'; " + script)


def distributions():
    import winreg

    try:
        key = winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                             r"Software\Microsoft\Windows\CurrentVersion\Lxss")
    except FileNotFoundError:
        return {}
    result = {}
    with key:
        for i in range(winreg.QueryInfoKey(key)[0]):
            sub = winreg.EnumKey(key, i)
            if not sub.startswith("{"):
                continue
            with winreg.OpenKey(key, sub) as entry:
                name = winreg.QueryValueEx(entry, "DistributionName")[0]
                result[name] = winreg.QueryValueEx(entry, "Version")[0]
    return result


def retire_guest(name):
    if name in distributions():
        run("Guest removal", "wsl.exe", "--unregister", name, timeout=75)
    require(not distributions(), "Guest registration remains")
    receipt("guest registration absent")


def remove_rule(name):
    powershell("Rule cleanup", f"""
        $rule = Get-NetFirewallRule -Name '{name}' -ErrorAction SilentlyContinue
        if ($rule) {{ $rule | Remove-NetFirewallRule }}
        if (Get-NetFirewallRule | Where-Object Name -eq '{name}') {{ throw 'Residual rule' }}
    """)
    receipt("test firewall rule absent")


def observe_windows_listener(host, prefix, port, name, pid):
    # A checked-in script with named scalar arguments avoids the legacy
    # PowerShell command-line parser for a multiline interpolated command.
    script = Path(__file__).with_name("installed_private_listener.ps1").resolve(strict=True)
    result = subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-File", str(script),
         "-HostAddress", host, "-PrefixLength", str(prefix), "-ListenerPort", str(port),
         "-RuleName", name, "-PeerProcessId", str(pid)],
        stdin=subprocess.DEVNULL, capture_output=True, timeout=45)
    if result.returncode or result.stderr.strip():
        # Report only fixed categories; never return raw PowerShell errors.
        raw = (result.stdout + result.stderr).replace(b"\0", b"")
        category = "shell-exit"
        for marker, label in ((b"ParserError", "shell-parser"),
                              (b"ParameterBinding", "shell-parameter-binding"),
                              (b"PSSecurityException", "shell-security"),
                              (b"UnauthorizedAccess", "shell-access"),
                              (b"CimException", "shell-cim")):
            if marker in raw:
                category = label
                break
        raise Refusal("Private WSL preflight process refused: " + category)
    return result.stdout.strip()


def verify_windows_listener(host, prefix, port, name, pid):
    status = observe_windows_listener(host, prefix, port, name, pid)
    allowed = (b"interface-query-failed", b"interface-count", b"interface-prefix",
               b"interface-kind", b"firewall-query-failed", b"rule-conflict",
               b"listener-query-failed", b"listener-count", b"listener-address", b"listener-port",
               b"outside-hosted-scope", b"invalid-address", b"observation-exception")
    require(status == b"ok", "Private WSL preflight refused: " +
            (status.decode("ascii") if status in allowed else "unexpected-observation"))


def firewall(stack, host, guest, prefix, port, name, pid):
    # All interpolated values have already been validated or were generated here.
    verify_windows_listener(host, prefix, port, name, pid)
    stack.callback(remove_rule, name)
    powershell("Scoped Windows rule", f"""
        $nic = (Get-NetIPAddress -AddressFamily IPv4 -IPAddress '{host}').InterfaceAlias
        New-NetFirewallRule -Name '{name}' -DisplayName '{name}' -Direction Inbound -Action Allow \
            -Protocol TCP -InterfaceAlias $nic -LocalAddress '{host}' -RemoteAddress '{guest}' \
            -LocalPort {port} -Enabled True -PolicyStore PersistentStore | Out-Null
    """)


def stop_peer(peer):
    if peer.poll() is None:
        peer.kill()
    peer.wait(timeout=10)
    peer.stdin.close()
    peer.stdout.close()


def read_line(peer, stage, limit=512):
    data = peer.stdout.readline(limit)
    if not data:
        status = peer.wait(timeout=10)
        raise Refusal(f"{stage} missing, guest exit {status}")
    require(data.endswith(b"\n"), stage + " oversized")
    if data.startswith(b"IQ-118 "):
        # The guest diagnostic is generated here and never echoes SDK stderr.
        raise Refusal("Guest reported " + data.decode("ascii").strip())
    return data.decode("ascii").strip()


def send_line(peer, value):
    peer.stdin.write(value.encode("ascii") + b"\n")
    peer.stdin.flush()


def isolate_guest(name, host, guest, prefix):
    # This VM has exactly one disposable distribution. Retain only the host
    # route on its private IPv4 link while the SDK participants are active.
    def route(*args):
        return run("Guest route " + args[0], "wsl.exe", "-d", name, "-u", "root",
                   "--cd", "/tmp", "--exec", "ip", "-4", "route", *args)

    network = str(ipaddress.IPv4Interface(f"{guest}/{prefix}").network)
    route("replace", host + "/32", "dev", "eth0", "src", guest)
    route("del", "default", "via", host, "dev", "eth0")
    route("del", network, "dev", "eth0")
    rows = route("show").decode("ascii").splitlines()
    require(len(rows) == 1 and rows[0].split()[:3] == [host, "dev", "eth0"],
            "Guest routes not restricted to host")
    receipt("guest IPv4 main table restricted to Windows peer")


def tc(name, *args):
    # WSL --exec does not resolve bare tc on the pinned Ubuntu image.
    return run("Guest traffic control " + " ".join(args[:2]), "wsl.exe",
               "-d", name, "-u", "root", "--cd", "/tmp", "--exec", "/usr/sbin/tc", *args)


def partition_rule(stack, name, role, host, guest, port):
    # Own a fresh classifier attachment on the isolated guest link.
    # Never replace an existing ingress/clsact qdisc or change its rules.
    direction = "egress" if role == "server" else "ingress"
    source, destination = (guest, host) if role == "server" else (host, guest)

    def qdiscs():
        return tc(name, "qdisc", "show", "dev", "eth0").decode("ascii").splitlines()

    def attached(rows):
        return [row for row in rows if re.match(r"qdisc (?:clsact|ingress) ", row)]

    original = qdiscs()
    require(not attached(original), "Existing guest classifier attachment")

    def remove():
        current = attached(qdiscs())
        require(len(current) <= 1 and all(row.startswith("qdisc clsact ") for row in current),
                "Unexpected guest classifier attachment")
        if current:
            tc(name, "qdisc", "del", "dev", "eth0", "clsact")
        require(qdiscs() == original, "Guest qdisc inventory changed")
        receipt("test traffic-control attachment and filter absent")

    stack.callback(remove)
    tc(name, "qdisc", "add", "dev", "eth0", "clsact")
    require(len(attached(qdiscs())) == 1, "Missing guest classifier attachment")
    tc(name, "filter", "add", "dev", "eth0", direction, "protocol", "ip",
       "pref", "115", "flower", "skip_hw", "src_ip", source + "/32",
       "dst_ip", destination + "/32", "ip_proto", "tcp", "dst_port", str(port),
       "action", "drop")

    def packets():
        report = tc(name, "-s", "filter", "show", "dev", "eth0", direction,
                    "pref", "115").decode("ascii")
        require("flower" in report and re.search(r"gact action drop\b", report),
                "Missing traffic-control drop action")
        counts = re.findall(r"Sent\s+\d+\s+bytes\s+(\d+)\s+pkt\s+\(dropped\s+(\d+),",
                            report)
        require(len(counts) == 1, "Missing or ambiguous traffic-control drop counter")
        sent, dropped = map(int, counts[0])
        require(dropped <= sent, "Invalid traffic-control drop counter")
        return dropped

    baseline = packets()
    receipt("exact guest TCP endpoint traffic-control partition installed")

    def observed():
        dropped = packets() - baseline
        require(dropped > 0, "No packet drop observed after partition barrier")
        receipt(f"test endpoint dropped packets={dropped}")

    return observed


def windows_sessions(peer, name, host, guest, prefix):
    from windows_distribution import DIGEST, META, metadata
    from qualify_installed_migration import VERSION
    require(type(prefix) is int and 1 <= prefix <= 32, "Invalid network prefix length")
    windows = consumer_binary("msvc")
    installed_prefix = Path("build/windows-sdk-consumer/original-installation")
    require(metadata((installed_prefix / META).read_bytes(), os.environ["GITHUB_SHA"])["version"] == VERSION,
            "Wrong installed Windows SDK version")
    stage_id = os.environ["STAGE_ID"]
    stage_digest = os.environ["STAGE_DIGEST"].removeprefix("sha256:")
    require(stage_id.isdecimal() and DIGEST.fullmatch(stage_digest), "Missing Windows SDK stage")
    require(windows.read_bytes().startswith(b"MZ"), "Invalid installed Windows SDK consumer")
    receipt(f"windows_sdk_stage={stage_id} stage_sha256={stage_digest}")
    linux = guest_path().read_bytes()
    digest = hashlib.sha256(linux).hexdigest()
    receipt("windows_sha256=" + hashlib.sha256(windows.read_bytes()).hexdigest())
    # Wait for the guest to consume its text header before sending raw bytes.
    send_line(peer, f"{len(linux)} {digest}")
    require(read_line(peer, "Binary channel") == "ready", "Guest not ready")
    peer.stdin.write(linux)
    peer.stdin.flush()
    require(read_line(peer, "Binary digest") == digest, "Guest binary changed")
    receipt("guest verified linux_sha256=" + digest)
    seen = set()
    for role in ("server", "client"):
        other = "server" if role == "client" else "client"
        effects = 0
        for index, case in enumerate(CASES):
            label = secrets.token_hex(16)
            send_line(peer, label)
            remote = base64.b64decode(read_line(peer, "Public descriptor", 24000), validate=True)
            check_public(remote, other)
            address = host if role == "server" else guest
            with participant(windows, role, case, address) as (child, root, raw), ExitStack() as rules:
                for value in (raw, remote):
                    for identity in (value[32:64], value[64:96]):
                        require(any(identity) and identity not in seen, "Stale incarnation or pin")
                        seen.add(identity)
                if role == "server":
                    port = check_public(raw, role)
                    firewall(rules, host, guest, prefix, port, name, child.pid)
                send_line(peer, base64.b64encode(raw).decode())
                exchange(root, remote, role)
                observed = None
                if case == "partition":
                    wait_marker(child, root / "ready", b"ready\n")
                    require(read_line(peer, "Guest fault barrier") == "ready " + label,
                            "Uncorrelated guest fault barrier")
                    port = check_public(raw if role == "server" else remote, "server")
                    observed = partition_rule(rules, name, role, host, guest, port)
                    send_line(peer, "go " + label)
                    release(root)
                result = complete(child, root, role, case)
                check_result(role, case, result)
                session, response = read_line(peer, "Guest result").split(" ", 1)
                require(session == label, "Uncorrelated guest result")
                check_result(other, case, response)
                if observed:
                    observed()
                server_result = result if role == "server" else response
                effects += int(server_result.rsplit("=", 1)[1])
                requests = "1,2,3" if case == "quota" else (
                    "none" if case in ("idle", "wrong-pin", "wrong-trust", "stale", "version") else "1")
                receipt(f"session={label} case={index+1} attempts={requests} "
                        f"Windows={result} Linux={response} cumulative_server_effects={effects}")
        require(effects == 8, "Unexpected cumulative effect count after fresh processes")
    require(read_line(peer, "Guest result") == "complete" and peer.wait(timeout=15) == 0,
            "Incomplete guest exchange")
    require(len(seen) == 4 * len(CASES) * 2, "Incomplete fresh identity inventory")
    receipt(f"{2 * len(CASES)} trials, {4 * len(CASES)} distinct incarnations and pins, "
            "both role assignments verified")


def probe(name):
    # Pass the reviewed source over the control channel, never over the test sockets.
    payload = base64.b64encode(zlib.compress(Path(__file__).read_bytes())).decode("ascii")
    code = "exec(__import__('zlib').decompress(__import__('base64').b64decode('" + payload + "')))"
    require(len(code) < 28000, "Guest command exceeds launch limit")
    with ExitStack() as stack:
        peer = subprocess.Popen(["wsl.exe", "-d", name, "-u", "nobody", "--cd", "/tmp",
                                 "--exec", "/usr/bin/python3", "-I", "-B", "-u", "-c", code, "guest"],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL)
        stack.callback(stop_peer, peer)
        timer = threading.Timer(340, peer.kill)
        timer.start()
        stack.callback(timer.cancel)
        host, guest, prefix, boot, pid, kernel = json.loads(read_line(peer, "Guest handshake"))
        require(type(prefix) is int and type(pid) is int and pid > 0
                and re.fullmatch(r"[a-zA-Z0-9.+_-]{1,100}", kernel)
                and "microsoft-standard-wsl2" in kernel.lower(), "Missing guest identity")
        validate_link(host, guest, prefix)
        fingerprint = hashlib.sha256(uuid.UUID(boot).bytes).hexdigest()[:16]
        receipt(f"Linux kernel={kernel} boot_label={fingerprint} pid={pid} distinct_private_link=true")
        isolate_guest(name, host, guest, prefix)
        # Check the guest facility before exchanging any SDK descriptors.
        tc(name, "qdisc", "show", "dev", "eth0")
        receipt("guest partition backend=tc-flower (read-only probe)")
        windows_sessions(peer, name, host, guest, prefix)


def main():
    from qualify_installed_migration import authorized
    from windows_distribution import clean_checkout

    env = os.environ
    event = json.loads(Path(env["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    require(authorized(env, event), "Outside authorized installed SDK trial")
    revision = env["GITHUB_SHA"]
    clean_checkout(revision)
    if sys.argv[1:] == ["stage"]:
        stage()
        clean_checkout(revision)
        return
    require(sys.platform == "win32", "Expected hosted Windows consumer")
    if sys.argv[1:] == ["fetch"]:
        fetch()
        return
    require(sys.argv[1:] == ["trial"] and "GH_TOKEN" not in env, "Invalid trial environment")
    with ExitStack() as cleanup:
        cleanup.callback(guest_path().unlink)
        trial(revision)
    require(not guest_path().exists(), "Residual guest executable")
    clean_checkout(revision)
    receipt("Task 118 extracted SDK qualification passed")


def trial(revision):
    boot = powershell("Windows boot", "(Get-CimInstance Win32_OperatingSystem).LastBootUpTime.Ticks")
    require(boot.isdigit(), "Missing Windows boot evidence")
    receipt(f"revision={revision} Windows={platform.version()} pid={os.getpid()} "
            f"boot_label={hashlib.sha256(boot).hexdigest()[:16]}")
    run("WSL runtime", "wsl.exe", "--version")
    config = Path.home() / ".wslconfig"
    require(not distributions() and not os.path.lexists(config), "Existing WSL state")
    name = "ue118-" + uuid.uuid4().hex
    with ExitStack() as cleanup:
        temporary = tempfile.TemporaryDirectory(dir=os.environ["RUNNER_TEMP"], prefix="ue118-")
        root = Path(temporary.name)

        def remove_files():
            temporary.cleanup()
            require(not os.path.lexists(config) and not root.exists(), "Residual test files")
            receipt("test directory and configuration absent")

        cleanup.callback(remove_files)
        image = root / "ubuntu.tar.gz"
        receipt("checking pinned Ubuntu 24.04.5 image")
        run("Ubuntu download", "curl.exe", "--proto", "=https", "--proto-redir", "=https",
            "--fail", "--silent", "--location", "--max-time", "180", "--max-filesize",
            "1073741824", "--output", image, IMAGE, timeout=190)
        with image.open("rb") as source:
            require(hashlib.file_digest(source, "sha256").hexdigest() == DIGEST,
                    "Unexpected Ubuntu image")
        receipt("verified Ubuntu sha256=" + DIGEST)
        with ExitStack() as stack:
            with config.open("x", encoding="ascii") as output:
                stack.callback(config.unlink)
                output.write("[wsl2]\nnetworkingMode=nat\nlocalhostForwarding=false\n")
            stack.callback(retire_guest, name)
            run("WSL 2 import", "wsl.exe", "--import", name, root / "guest", image,
                "--version", "2", timeout=160)
            require(distributions() == {name: 2}, "Unexpected WSL inventory or version")
            receipt("one test-owned WSL 2 registration")
            probe(name)


if __name__ == "__main__":
    try:
        if sys.platform == "linux" and sys.argv == ["-c", "guest"]:
            linux_peer()
        else:
            main()
    except Refusal as error:
        receipt(str(error))
        sys.exit(1)
    except Exception as error:
        receipt("failed with " + type(error).__name__ + " at line "
                + str(traceback.extract_tb(error.__traceback__)[-1].lineno))
        sys.exit(1)
