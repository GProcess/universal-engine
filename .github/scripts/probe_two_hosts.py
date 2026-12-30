"""Task 114 facility probe only. No product qualification or deployment."""
import base64
from contextlib import ExitStack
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
import traceback
import uuid

REF = "refs/heads/dev/preflight/task-114-two-host-operation"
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
    print("TH-114 " + message, flush=True)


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


def bound(address):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        sock.settimeout(20)
        if sys.platform == "win32":
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        sock.bind((address, 0))
        return sock
    except Exception:
        sock.close()
        raise


def exchange(stream, local, peer, label, server):
    stream.settimeout(15)
    require(stream.getsockname()[0] == local and stream.getpeername()[0] == peer,
            "Unexpected TCP path")
    request, reply = b"trial:" + label, b"reply:" + label
    if not server:
        stream.sendall(request)
        stream.shutdown(socket.SHUT_WR)
    expected = request if server else reply
    with stream.makefile("rb") as reader:
        require(reader.read(len(expected) + 1) == expected, "Unexpected trial payload")
    if server:
        stream.sendall(reply)
        stream.shutdown(socket.SHUT_WR)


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
    port, first, second = input().split()
    with bound(guest) as client:
        client.connect((host, int(port)))
        exchange(client, guest, host, first.encode("ascii"), False)
    with bound(guest) as listener:
        listener.listen(1)
        print(listener.getsockname()[1], flush=True)
        with listener.accept()[0] as stream:
            exchange(stream, guest, host, second.encode("ascii"), True)
    print("complete", flush=True)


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


def firewall(stack, host, guest, prefix, port, name):
    # All interpolated values have already been validated or were generated here.
    powershell("Private WSL interface and rule preflight", f"""
        $ip = @(Get-NetIPAddress -AddressFamily IPv4 -IPAddress '{host}')
        if ($ip.Count -ne 1 -or $ip[0].PrefixLength -ne {prefix} -or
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


def read_line(peer, stage):
    data = peer.stdout.readline(512)
    if not data:
        status = peer.wait(timeout=10)
        raise Refusal(f"{stage} missing, guest exit {status}")
    require(data.endswith(b"\n"), stage + " oversized")
    return data.decode("ascii").strip()


def probe(name):
    # Pass the reviewed source over the control channel, never over the test sockets.
    payload = base64.b64encode(Path(__file__).read_bytes()).decode("ascii")
    code = "exec(__import__('base64').b64decode('" + payload + "'))"
    require(len(code) < 28000, "Guest command exceeds launch limit")
    with ExitStack() as stack:
        peer = subprocess.Popen(["wsl.exe", "-d", name, "-u", "nobody", "--cd", "/tmp",
                                 "--exec", "/usr/bin/python3", "-I", "-B", "-u", "-c", code, "guest"],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL)
        stack.callback(stop_peer, peer)
        timer = threading.Timer(150, peer.kill)
        timer.start()
        stack.callback(timer.cancel)
        host, guest, prefix, boot, pid, kernel = json.loads(read_line(peer, "Guest handshake"))
        require(type(prefix) is int and type(pid) is int and pid > 0
                and re.fullmatch(r"[a-zA-Z0-9.+_-]{1,100}", kernel)
                and "microsoft-standard-wsl2" in kernel.lower(), "Missing guest identity")
        validate_link(host, guest, prefix)
        fingerprint = hashlib.sha256(uuid.UUID(boot).bytes).hexdigest()[:16]
        receipt(f"Linux kernel={kernel} boot_label={fingerprint} pid={pid} distinct_private_link=true")
        first, second = secrets.token_hex(16), secrets.token_hex(16)
        with bound(host) as listener:
            port = listener.getsockname()[1]
            firewall(stack, host, guest, prefix, port, name)
            listener.listen(1)
            peer.stdin.write(f"{port} {first} {second}\n".encode("ascii"))
            peer.stdin.flush()
            with listener.accept()[0] as stream:
                exchange(stream, host, guest, first.encode("ascii"), True)
        port = int(read_line(peer, "Guest listener"))
        require(1024 <= port <= 65535, "Invalid guest port")
        receipt(f"Linux to Windows verified trial={first}")
        with bound(host) as client:
            client.connect((guest, port))
            exchange(client, host, guest, second.encode("ascii"), False)
        require(read_line(peer, "Guest result") == "complete" and peer.wait(timeout=15) == 0,
                "Incomplete guest exchange")
        receipt(f"Windows to Linux verified trial={second}")


def main():
    env = os.environ
    require(sys.platform == "win32" and env.get("RUNNER_ENVIRONMENT") == "github-hosted"
            and env.get("GITHUB_REPOSITORY") == "GProcess/universal-engine"
            and env.get("GITHUB_EVENT_NAME") == "push" and env.get("GITHUB_REF") == REF
            and env.get("GITHUB_RUN_ATTEMPT") == "1", "Outside authorized trial")
    revision = run("Git revision", "git", "rev-parse", "HEAD").decode("ascii")
    require(revision == env["GITHUB_SHA"], "Unexpected checkout")
    boot = powershell("Windows boot", "(Get-CimInstance Win32_OperatingSystem).LastBootUpTime.Ticks")
    require(boot.isdigit(), "Missing Windows boot evidence")
    receipt(f"revision={revision} Windows={platform.version()} pid={os.getpid()} "
            f"boot_label={hashlib.sha256(boot).hexdigest()[:16]}")
    run("WSL runtime", "wsl.exe", "--version")
    config = Path.home() / ".wslconfig"
    require(not distributions() and not os.path.lexists(config), "Existing WSL state")
    name = "ue114-" + uuid.uuid4().hex
    with ExitStack() as cleanup:
        temporary = tempfile.TemporaryDirectory(dir=env["RUNNER_TEMP"], prefix="ue114-")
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
    receipt("hosted readiness probe passed, no product qualification")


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
