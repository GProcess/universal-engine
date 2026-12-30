"""Task 115 hosted qualification of the optional two-host SDK example."""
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

BRANCH = "dev/task-115-interruption-recovery"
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
    print("IR-115 " + message, flush=True)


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
CASES = ("invocation-denial", "good", "disconnect", "restart", "idle", "good",
         "cancel", "partition", "idle", "good")
GUEST_LIMIT = 16 * 1024 * 1024
PUBLIC_LIMIT = 98 + 16384


def guest_path():
    return Path(os.environ["RUNNER_TEMP"]) / "ue115-linux"


def fetch():
    import io
    import zipfile
    from provider_receipt import data, request

    artifact = os.environ["UE_GUEST_ID"]
    digest = os.environ["UE_GUEST_DIGEST"].removeprefix("sha256:")
    require(artifact.isdecimal() and re.fullmatch("[0-9a-f]{64}", digest), "Missing producer")
    path = "/repos/GProcess/universal-engine/actions/artifacts/" + artifact
    record = data(path)
    require(record["name"] == "two-host-linux-" + os.environ["GITHUB_RUN_ATTEMPT"]
            and str(record["workflow_run"]["id"]) == os.environ["GITHUB_RUN_ID"]
            and record["workflow_run"]["head_repository_id"] == record["workflow_run"]["repository_id"]
            and str(record["id"]) == artifact and not record["expired"]
            and record["digest"] == "sha256:" + digest, "Wrong Linux artifact provenance")
    with request(path + "/zip") as response:
        payload = response.read(GUEST_LIMIT + 1)
    require(len(payload) == record["size_in_bytes"] <= GUEST_LIMIT
            and hashlib.sha256(payload).hexdigest() == digest, "Wrong Linux artifact")
    with zipfile.ZipFile(io.BytesIO(payload)) as archive:
        entry, = archive.infolist()
        require(entry.filename == "ue_remote_instance_tests" and entry.file_size <= GUEST_LIMIT
                and not entry.flag_bits & 1, "Unexpected Linux inventory")
        binary = archive.read(entry)
    require(binary.startswith(b"\x7fELF") and len(binary) == entry.file_size, "Invalid guest file")
    with guest_path().open("xb") as output:
        output.write(binary)
    receipt(f"same_run_artifact={artifact} zip_sha256={digest} linux_sha256="
            + hashlib.sha256(binary).hexdigest())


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
    with tempfile.TemporaryDirectory(prefix="ue115-peer-") as directory:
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
    outcomes = {
        "good": ("confirmed-42",), "invocation-denial": ("not-dispatched",),
        "disconnect": ("indeterminate",), "cancel": ("not-dispatched",),
        "idle": ("idle-no-request",),
        "restart": ("terminated-after-effect",) if role == "server" else ("indeterminate",),
        "partition": ("not-dispatched",) if role == "server" else
                     ("not-dispatched", "indeterminate"),
    }[case]
    effects = int(role == "server" and case in ("good", "disconnect", "restart"))
    require(result in [f"{role} {case} {value} effects={effects}" for value in outcomes],
            "Unexpected SDK outcome or effect count")


def linux_sessions(host, guest):
    import resource

    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    with tempfile.TemporaryDirectory(prefix="ue115-linux-") as directory:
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


def firewall(stack, host, guest, prefix, port, name, pid):
    # All interpolated values have already been validated or were generated here.
    powershell("Private WSL interface and rule preflight", f"""
        $ip = @(Get-NetIPAddress -AddressFamily IPv4 -IPAddress '{host}')
        $listener = @(Get-NetTCPConnection -OwningProcess {pid} -State Listen)
        if ($listener.Count -ne 1 -or $listener[0].LocalAddress -ne '{host}' -or
            $listener[0].LocalPort -ne {port} -or $ip.Count -ne 1 -or $ip[0].PrefixLength -ne {prefix} -or
            $ip[0].InterfaceAlias -notlike 'vEthernet (WSL*' -or
            (Get-NetFirewallRule -Name '{name}' -ErrorAction SilentlyContinue)) {{
            throw 'Unexpected network or rule conflict'
        }}
    """)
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
    if data.startswith(b"IR-115 "):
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


def partition_command(name, backend, *args):
    return run(f"Guest partition {backend} {args[0]}", "wsl.exe", "-d", name,
               "-u", "root", "--cd", "/tmp", "--exec", backend, "-w", "2",
               "-t", "filter", *args)


def select_partition_backend(name):
    # The disposable WSL kernel may support a different xtables backend
    # from the guest's default alternative. Probe both chains without
    # changing any rule, and retain one backend for the complete trial.
    for backend in ("iptables", "iptables-legacy", "iptables-nft"):
        try:
            for chain in ("INPUT", "OUTPUT"):
                rows = partition_command(name, backend, "-S", chain).decode("ascii").splitlines()
                require(any(row.startswith(f"-P {chain} ") for row in rows),
                        f"Guest partition {backend} missing chain policy")
                partition_command(name, backend, "-L", chain, "-v", "-x", "-n")
        except Refusal as error:
            receipt(str(error))
            continue
        receipt(f"guest partition backend={backend}")
        return backend
    # iproute2 is already used by the private-link isolation. Traffic
    # control can enforce the same endpoint cut without xtables.
    tc(name, "qdisc", "show", "dev", "eth0")
    receipt("guest partition backend=tc-flower (read-only probe)")
    return "tc-flower"


def tc(name, *args):
    return run("Guest traffic control " + " ".join(args[:2]), "wsl.exe",
               "-d", name, "-u", "root", "--cd", "/tmp", "--exec", "tc", *args)


def tc_partition(stack, name, role, host, guest, port):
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


def partition_rule(stack, name, backend, label, role, host, guest, port):
    if backend == "tc-flower":
        return tc_partition(stack, name, role, host, guest, port)
    # Cut only client-to-server TCP traffic in the test-owned guest.
    chain = "OUTPUT" if role == "server" else "INPUT"
    source, destination = (guest, host) if role == "server" else (host, guest)
    tag = "ue115-" + label
    spec = ("-p", "tcp", "-s", source, "-d", destination, "--dport", str(port),
            "-m", "comment", "--comment", tag, "-j", "DROP")

    def rule(*args):
        return partition_command(name, backend, *args)

    def matching():
        return [row for row in rule("-S", chain).decode("ascii").splitlines() if tag in row]

    def packets():
        rows = [row for row in rule("-L", chain, "-v", "-x", "-n").decode("ascii").splitlines()
                if tag in row]
        require(len(rows) == 1 and rows[0].split()[0].isdigit(), "Missing partition counter")
        return int(rows[0].split()[0])

    def remove():
        rows = matching()
        require(len(rows) <= 1, "Ambiguous test rule")
        if rows:
            rule("-D", chain, *spec)
        require(not matching(), "Residual partition rule")
        receipt("test partition rule absent")

    require(not matching(), "Partition rule collision")
    stack.callback(remove)
    rule("-I", chain, "1", *spec)
    rule("-C", chain, *spec)
    baseline = packets()
    receipt("exact guest TCP endpoint partition installed")

    def observed():
        dropped = packets() - baseline
        require(dropped > 0, "No packet drop observed after partition barrier")
        receipt(f"test endpoint dropped packets={dropped}")

    return observed


def windows_sessions(peer, name, host, guest, prefix, backend):
    windows = (Path("build/Windows/release") / "ue_remote_instance_tests.exe").resolve(strict=True)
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
                    observed = partition_rule(rules, name, backend, label, role, host, guest, port)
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
                requests = "none" if case == "idle" else "1"
                receipt(f"session={label} case={index+1} attempts={requests} "
                        f"Windows={result} Linux={response} cumulative_server_effects={effects}")
        require(effects == 5, "Unexpected cumulative effect count after fresh processes")
    require(read_line(peer, "Guest result") == "complete" and peer.wait(timeout=15) == 0,
            "Incomplete guest exchange")
    require(len(seen) == 4 * len(CASES) * 2, "Incomplete fresh identity inventory")
    receipt("20 trials, 40 distinct incarnations and pins, both role assignments verified")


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
        backend = select_partition_backend(name)
        windows_sessions(peer, name, host, guest, prefix, backend)


def main():
    env = os.environ
    require(sys.platform == "win32" and env.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and env.get("GITHUB_REPOSITORY") == "GProcess/universal-engine"
            and env.get("UE_PRESET") == "release", "Outside authorized trial")
    event = json.loads(Path(env["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    if env.get("GITHUB_EVENT_NAME") == "pull_request":
        head = event["pull_request"]["head"]
        require(head["repo"]["full_name"] == env["GITHUB_REPOSITORY"]
                and head["ref"] == BRANCH and event["pull_request"]["base"]["ref"] == "main",
                "Untrusted PR")
    else:
        require(env.get("GITHUB_EVENT_NAME") == "push" and env.get("GITHUB_REF") == "refs/heads/main"
                and event["head_commit"]["message"].startswith("Task 115 — Interruption and recovery")
                and not event["forced"], "Unexpected push")
    revision = run("Git revision", "git", "rev-parse", "HEAD").decode("ascii")
    require(revision == env["GITHUB_SHA"], "Unexpected checkout")
    if sys.argv[1:] == ["fetch"]:
        fetch()
        return
    require(sys.argv[1:] == ["trial"] and "GH_TOKEN" not in env, "Invalid trial environment")
    with ExitStack() as cleanup:
        cleanup.callback(guest_path().unlink)
        trial(revision)
    require(not guest_path().exists(), "Residual guest executable")
    receipt("Task 115 SDK qualification passed")


def trial(revision):
    boot = powershell("Windows boot", "(Get-CimInstance Win32_OperatingSystem).LastBootUpTime.Ticks")
    require(boot.isdigit(), "Missing Windows boot evidence")
    receipt(f"revision={revision} Windows={platform.version()} pid={os.getpid()} "
            f"boot_label={hashlib.sha256(boot).hexdigest()[:16]}")
    run("WSL runtime", "wsl.exe", "--version")
    config = Path.home() / ".wslconfig"
    require(not distributions() and not os.path.lexists(config), "Existing WSL state")
    name = "ue115-" + uuid.uuid4().hex
    with ExitStack() as cleanup:
        temporary = tempfile.TemporaryDirectory(dir=os.environ["RUNNER_TEMP"], prefix="ue115-")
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
