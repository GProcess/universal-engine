"""Build and exercise only the explicit, trusted Applications deployment."""
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

SOURCE = Path(__file__).resolve().parents[2]
WINDOWS = sys.platform == "win32"
SUFFIX = ".exe" if WINDOWS else ""
HOST = "bin/universal-engine-applications" + SUFFIX
PARSER = "bin/applications/parser" + SUFFIX
WORKER = "bin/applications/worker" + SUFFIX
DOMAINS = ("measurements", "logs")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def notices(stage, triple, rust):
    compiler = stage / f"rustc-{rust}-{triple}"
    cargo = stage / f"cargo-{rust}-{triple}"
    files = {"licenses/" + file.name: file.read_bytes()
             for file in (SOURCE / "licenses/interop").glob("*.txt")}
    files["licenses/nlohmann-json-3.12.0.txt"] = (SOURCE / "licenses/nlohmann-json-3.12.0.txt").read_bytes()
    for name in ("COPYRIGHT", "LICENSE-APACHE", "LICENSE-MIT"):
        files["licenses/rust/" + name] = (compiler / name).read_bytes()
    files["licenses/rust/COPYRIGHT-library.html"] = (
        compiler / "rustc/share/doc/rust/COPYRIGHT-library.html").read_bytes()
    files["licenses/cargo/LICENSE-THIRD-PARTY"] = (cargo / "LICENSE-THIRD-PARTY").read_bytes()
    registry, = (stage / "c/registry/src").iterdir()
    for crate, names in (("spin-0.9.9", ["LICENSE"]), ("libm-0.2.16", ["LICENSE.txt"]),
                         ("bitflags-2.13.3", ["LICENSE-MIT", "LICENSE-APACHE"])):
        for name in names:
            files[f"licenses/{crate}/{name}"] = (registry / crate / name).read_bytes()
    for crate in ("wasmi-2.0.6", "wasmi_core-2.0.6", "wasmi_collections-2.0.6",
                  "wasmi_ir-2.0.6", "wasmparser-0.228.0"):
        vcs = json.loads((registry / crate / ".cargo_vcs_info.json").read_bytes())
        expected = ("e66235859a6ec0502bf6f9dcc358953eda4cafcc" if crate.startswith("wasmparser")
                    else "73043945031ca07ab283bcad9d0d45c0c01cb4c7")
        require(vcs["git"]["sha1"] == expected, "Review upstream licenses")
    require(len(files) == 16 and all(files.values()), "Missing notices")
    return files


def package(build, stage, triple, rust, parser, worker, guest):
    info = (build / "ue-build-info/Release/build-info.txt").read_bytes()
    meta = dict(line.split("=", 1) for line in info.decode().splitlines())
    system, compiler, extension = (("windows", "msvc", "zip") if WINDOWS
                                   else ("linux", "gcc", "tar.gz"))
    require(meta["system"].lower() == system and meta["configuration"] == "Release"
            and meta["compiler"] == ("MSVC" if WINDOWS else "GNU")
            and meta["architecture"] == "x64" and meta["source_state"] == "clean"
            and re.fullmatch("[0-9a-f]{40}", meta["source_revision"]), "Unexpected build")
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=SOURCE, text=True).strip()
    require(head == meta["source_revision"] and not subprocess.check_output(
        ["git", "status", "--porcelain", "--untracked-files=no"], cwd=SOURCE), "Stale build metadata")
    files = notices(stage, triple, rust)
    files.update({HOST: (build / ("ue_installed_applications" + SUFFIX)).read_bytes(),
                  PARSER: (build / "applications" / ("parser" + SUFFIX)).read_bytes(),
                  WORKER: (build / "applications" / ("worker" + SUFFIX)).read_bytes(),
                  "LICENSE": (SOURCE / "LICENSE").read_bytes(),
                  "README.md": (SOURCE / "examples/interop/Installed.md").read_bytes(),
                  "Cargo.lock": (SOURCE / "src/interop/wasm/Cargo.lock").read_bytes(),
                  "build-info.txt": info})
    require(digest(files[PARSER]) == parser and digest(files[WORKER]) == worker
            and digest((stage / "group.wasm").read_bytes()) == guest, "Changed deployment")
    for domain in DOMAINS:
        for ending in ("-plan.json", "-request.json", ".tsv"):
            name = domain + ending
            files["examples/" + name] = (SOURCE / "examples/interop" / name).read_bytes()
    files["deployment.json"] = (json.dumps(dict(rust=rust, target=triple, parser=parser,
                                                worker=worker, guest=guest), sort_keys=True) + "\n").encode()
    files["SHA256SUMS"] = "".join(f"{digest(data)}  {name}\n"
                                  for name, data in sorted(files.items())).encode()
    folder = stage / "output"
    folder.mkdir(exist_ok=True)
    archive = folder / f"universal-engine-{meta['version']}-{system}-x64-{compiler}-release-applications.{extension}"
    if WINDOWS:
        with zipfile.ZipFile(archive, "x", zipfile.ZIP_DEFLATED) as out:
            for name, data in sorted(files.items()):
                out.writestr(name, data)
    else:
        with tarfile.open(archive, "x:gz") as out:
            for name, data in sorted(files.items()):
                entry = tarfile.TarInfo(name)
                entry.mode = 0o755 if name.startswith("bin/") else 0o644
                entry.size = len(data)
                out.addfile(entry, io.BytesIO(data))
    checksum = digest(archive.read_bytes())
    (folder / (archive.name + ".sha256")).write_bytes(f"{checksum}  {archive.name}\n".encode())
    with tempfile.TemporaryDirectory() as temp:
        test(Path(temp).resolve(), archive, files)
    target = build / "applications-dist"
    target.mkdir(exist_ok=True)
    require(all(item.name in (archive.name, archive.name + ".sha256") and item.is_file()
                and not item.is_symlink() for item in target.iterdir()), "Unexpected prior output")
    for item in (archive, folder / (archive.name + ".sha256")):
        os.replace(item, target / item.name)
    print("Applications archive", archive.name, checksum, len(files), "files",
          sum(map(len, files.values())), "installed bytes")


def test(root, archive, files):
    # Extract only our newly built package in a private, fresh directory.
    original = root / "original"
    shutil.unpack_archive(archive, original)
    require({p.relative_to(original).as_posix(): p.read_bytes()
             for p in original.rglob("*") if p.is_file()} == files, "Archive mismatch")
    relocated = root / "moved prefix"
    original.rename(relocated)
    for name in (HOST, PARSER, WORKER):
        command = ["dumpbin", "/dependents"] if WINDOWS else ["readelf", "-d"]
        output = subprocess.check_output([*command, relocated / name], text=True, errors="replace")
        entries = [line.strip() for line in output.splitlines()
                   if line.strip().lower().endswith(".dll") or "(NEEDED)" in line]
        require(entries and "RUNPATH" not in output and "RPATH" not in output, "Review dependencies")
        print("Imports", name, entries)

    # A complete working-directory decoy must never satisfy missing companions.
    shutil.copytree(relocated / "bin/applications", root / "applications")
    env = {"PATH": ""}
    if WINDOWS:
        system = os.environ["SystemRoot"]
        env.update(SystemRoot=system, PATH=system + r"\System32")
        if "OPENSSL_ROOT_DIR" in os.environ:
            env["PATH"] += os.pathsep + str(Path(os.environ["OPENSSL_ROOT_DIR"]) / "bin")
    host = relocated / HOST
    for name in (PARSER, WORKER):
        child = relocated / name
        child.unlink()
        for replacement in (None, files[WORKER if name == PARSER else PARSER], files[name] + b"!"):
            if replacement is not None:
                child.write_bytes(replacement)
            denied = subprocess.run([host, "list"], cwd=root, env=env, capture_output=True, timeout=15)
            require(denied.returncode == 1 and not denied.stdout and
                    denied.stderr.strip() == b"Application deployment unavailable.", "Unexpected admission")
        child.write_bytes(files[name])
        child.chmod(0o755)
    subprocess.run([sys.executable, "-I", "-B", SOURCE / "tests/interop/applications.py",
                    host, "--installed"], cwd=root, env=env, timeout=90, check=True)
    print("Relocation, six companion refusals and offline execution passed")


if __name__ == "__main__":
    package(Path(sys.argv[1]), Path(sys.argv[2]), *sys.argv[3:])
