"""Verify original Applications bytes against an independently trusted checkout and pins."""
import io
import json
import re
import tarfile
import zipfile

from audit_distributions import read_archive, require, sha256
from build_audit_manifest import SHA, git, release_identity

# Extracted from the reviewed locked crates and pinned Rust 1.101.0 components.
NOTICES = {
    "bitflags-2.13.3/LICENSE-APACHE": "a60eea817514531668d7e00765731449fe14d059d3249e0bc93b36de45f759f2",
    "bitflags-2.13.3/LICENSE-MIT": "6485b8ed310d3f0340bf1ad1f47645069ce4069dcc6bb46c7d5c6faf41de1fdb",
    "spin-0.9.9/LICENSE": "6ac8711fb340c62ce0a4ecd463342d3fa0e8e70de697c863a2e1c0c53006003c",
    "libm-0.2.16/LICENSE.txt": "3823dda7cf046602f4b4e77ec8e227863dc4736037cc85bb33d9f19febe16bb7",
    "cargo/LICENSE-THIRD-PARTY": "cbc759b1f17a2ac38fe3eb9e9563b1a08ba0f900611c49faaf68b46907b6d898",
    "rust/COPYRIGHT": "172020dbfd5b53a226dfde77616190a48dcff519b0bc0e6deb91a8450782c4af",
    "rust/COPYRIGHT-library.html": "6ff267b906703be75054cd9148037ad347f3afa78f189108e60bd9933a0e3766",
    "rust/LICENSE-APACHE": "62c7a1e35f56406896d7aa7ca52d0cc0d272ac022b5d2796e7d6905db8a3636a",
    "rust/LICENSE-MIT": "b71bd43a069ca0641a9ecfe585ca7b3c53b5cc1608f8b68321168698e28b5ea1",
}


def unpack(blob, fmt):
    files = read_archive(blob, fmt)
    if fmt == "zip":
        with zipfile.ZipFile(io.BytesIO(blob)) as archive:
            require(all(info.orig_filename == info.filename and info.filename in files
                        for info in archive.infolist()), "Noncanonical ZIP entry")
    else:
        with tarfile.open(fileobj=io.BytesIO(blob), mode="r|gz") as archive:
            for info in archive:
                mode = 0o755 if info.name.startswith("bin/") else 0o644
                require(info.name in files and info.mode == mode, "Wrong TAR entry or mode")
    return files


def audit(revision, compiler, outer, provider_sha, parser, worker, guest, guest_size):
    require(SHA.fullmatch(revision) and compiler in ("gcc", "msvc") and
            sha256(outer) == provider_sha, "Unexpected Applications provider")
    windows = compiler == "msvc"
    system, suffix, fmt, target = (("windows", ".exe", "zip", "x86_64-pc-windows-msvc") if windows
                                    else ("linux", "", "tar.gz", "x86_64-unknown-linux-gnu"))

    def source(path):
        return git("show", revision + ":" + path)

    version = release_identity(source("CMakeLists.txt").decode())
    name = f"universal-engine-{version}-{system}-x64-{compiler}-release-applications.{fmt}"
    package = unpack(outer, "zip")
    require(set(package) == {name, name + ".sha256"}, "Unexpected provider inventory")
    inner = sha256(package[name])
    require(package[name + ".sha256"] == f"{inner}  {name}\n".encode(), "Wrong sidecar")
    files = unpack(package[name], fmt)
    host = "bin/universal-engine-applications" + suffix
    child = "bin/applications/parser" + suffix
    engine = "bin/applications/worker" + suffix
    sources = {"LICENSE": "LICENSE", "README.md": "examples/interop/Installed.md",
               "Cargo.lock": "src/interop/wasm/Cargo.lock",
               "licenses/nlohmann-json-3.12.0.txt": "licenses/nlohmann-json-3.12.0.txt"}
    for domain in ("measurements", "logs"):
        for ending in ("-plan.json", "-request.json", ".tsv"):
            sources["examples/" + domain + ending] = "examples/interop/" + domain + ending
    for notice in ("libm-0.2.16-source-notices", "wasmi-LICENSE-APACHE", "wasmi-LICENSE-MIT",
                   "wasm-tools-LICENSE-APACHE", "wasm-tools-LICENSE-MIT",
                   "wasm-tools-LICENSE-Apache-2.0_WITH_LLVM-exception"):
        sources[f"licenses/{notice}.txt"] = f"licenses/interop/{notice}.txt"
    expected = set(sources) | {"licenses/" + n for n in NOTICES}
    require(set(files) == expected | {host, child, engine, "SHA256SUMS", "build-info.txt",
                                      "deployment.json"}, "Unexpected Applications inventory")
    for path, original in sources.items():
        require(files[path] == source(original), "Source mismatch " + path)
    for path, digest in NOTICES.items():
        require(sha256(files["licenses/" + path]) == digest, "Notice mismatch " + path)
    hashes = "".join(f"{sha256(files[k])}  {k}\n" for k in sorted(files) if k != "SHA256SUMS")
    require(files["SHA256SUMS"] == hashes.encode(), "Wrong file checksums")
    pairs = [line.split("=", 1) for line in files["build-info.txt"].decode().splitlines()]
    meta = dict(pairs)
    identity = dict(product="Universal Engine", version=version, source_revision=revision,
                    source_state="clean", system=system.capitalize(), architecture="x64",
                    compiler="MSVC" if windows else "GNU", configuration="Release",
                    source_metadata_scope="configure-time snapshot", cpp_standard="23",
                    library_type="static")
    require(len(pairs) == len(meta) and identity.items() <= meta.items() and
            set(meta) - set(identity) == {"compiler_version", "cmake_version", "system_version"}
            and all(meta.values()), "Invalid build metadata")
    pins = dict(rust="1.101.0", target=target, parser=parser, worker=worker, guest=guest)
    require(files["deployment.json"] == (json.dumps(pins, sort_keys=True) + "\n").encode()
            and sha256(files[child]) == parser and sha256(files[engine]) == worker
            and (parser + worker + guest).encode() in files[host], "Invalid deployment binding")
    magic = b"\0asm\x01\0\0\0"
    require(0 < guest_size <= 262144 and any(
        sha256(files[engine][m.start():m.start()+guest_size]) == guest
        for m in re.finditer(magic, files[engine])), "Missing embedded guest")
    return dict(compiler=compiler, revision=revision, outer=provider_sha, archive=inner,
                host=sha256(files[host]), files=len(files), bytes=sum(map(len, files.values())),
                compressed=len(package[name]), notices=len(NOTICES) + 7)
