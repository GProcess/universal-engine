#!/usr/bin/env python3
"""Authenticated-source OpenSSL CI kit; exact candidate provider handoff."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import urllib.parse

from provider_receipt import complete_list, data, request
from windows_distribution import MAX_BYTES, make_zip, read_zip, require, safe_path, write_tree

VERSION = "3.5.10"
SOURCE = "809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03"
SIGNATURE = "4e5d2a47208b18db1859b1c612bdb09b57a53c2941b643ace215081a0582798d"
FINGERPRINT = "B146647E45A7B33947AB226B2A2C87D161692D40"
FLAGS = "VC-WIN64A shared no-tests --release --libdir=lib"
REQUIRED = {
    "bin/openssl.exe", "bin/libcrypto-3-x64.dll", "bin/libssl-3-x64.dll",
    "lib/libcrypto.lib", "lib/libssl.lib", "include/openssl/ssl.h",
    "include/openssl/opensslv.h", "ssl/openssl.cnf", "LICENSE.txt",
}
SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
ID = re.compile(r"[1-9][0-9]*\Z")
MEMBER = re.compile(
    r"include/openssl/[A-Za-z0-9_]+\.(?:h|c)|"
    r"lib/(?:ossl-modules|engines-3)/[A-Za-z0-9_-]+\.dll"
)


def digest(blob):
    return hashlib.sha256(blob).hexdigest()


def json_bytes(value):
    return (json.dumps(value, sort_keys=True, separators=(",", ":")) + "\n").encode()


def check_source(tarball, signature):
    require(tarball.stat().st_size == 53337293 and signature.stat().st_size == 931,
            "Unexpected OpenSSL source or signature length")
    require(digest(tarball.read_bytes()) == SOURCE and digest(signature.read_bytes()) == SIGNATURE,
            "OpenSSL source or detached signature hash mismatch")


def check_signature(status):
    lines = [line.split() for line in status.splitlines() if line.startswith("[GNUPG:] ")]
    invalid = {"BADSIG", "ERRSIG", "EXPSIG", "EXPKEYSIG", "REVKEYSIG", "NO_PUBKEY",
               "FAILURE", "ERROR", "NODATA", "KEYEXPIRED", "SIGEXPIRED", "KEYREVOKED"}
    require(all(len(line) >= 2 for line in lines), "Malformed GnuPG status")
    valid = [line for line in lines if line[1] == "VALIDSIG"]
    require(not any(line[1] in invalid for line in lines)
            and len(valid) == 1 and len(valid[0]) == 12
            and valid[0][-1] == FINGERPRINT
            and re.fullmatch(r"[A-F0-9]{40,64}", valid[0][2]) is not None
            and sum(line[1] == "GOODSIG" for line in lines) == 1,
            "OpenSSL release signature does not establish the pinned primary key")
    return valid[0][2]


def context():
    revision, run, attempt = (os.environ[name] for name in
                              ("GITHUB_SHA", "GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT"))
    require(SHA.fullmatch(revision) and ID.fullmatch(run) and ID.fullmatch(attempt),
            "Invalid same-run identity")
    return revision, run, attempt


def allowed(name):
    return name in REQUIRED or MEMBER.fullmatch(name) is not None


def verify_files(files):
    require(REQUIRED <= set(files) and all(allowed(name) and safe_path(name) == name
                                         for name in files), "Unexpected OpenSSL kit inventory")
    require(len(files) <= 500 and len({name.casefold() for name in files}) == len(files)
            and all(files.values()) and sum(map(len, files.values())) <= MAX_BYTES,
            "Invalid OpenSSL kit file inventory")


def validate(payload, revision, run, attempt):
    require("openssl.json" in payload, "Missing OpenSSL provenance")
    manifest = json.loads(payload["openssl.json"])
    require(set(manifest) == {"schema", "revision", "run", "attempt", "version", "source",
                              "signature", "primary_key", "signing_key", "flags", "compiler", "files"}
            and manifest["schema"] == 1 and manifest["revision"] == revision
            and manifest["run"] == run and manifest["attempt"] == attempt
            and manifest["version"] == VERSION and manifest["source"] == SOURCE
            and manifest["signature"] == SIGNATURE and manifest["primary_key"] == FINGERPRINT
            and isinstance(manifest["signing_key"], str)
            and re.fullmatch(r"[A-F0-9]{40,64}", manifest["signing_key"])
            and manifest["flags"] == FLAGS and isinstance(manifest["compiler"], str)
            and re.fullmatch(r"[0-9.]+", manifest["compiler"]),
            "Wrong OpenSSL producer provenance")
    files = {name: blob for name, blob in payload.items() if name != "openssl.json"}
    verify_files(files)
    require(manifest["files"] == {name: digest(blob) for name, blob in files.items()},
            "OpenSSL kit file hash or inventory mismatch")
    return manifest, files


def prepare(root, stage, compiler, status):
    revision, run, attempt = context()
    signer = check_signature(status.read_text(encoding="utf-8-sig"))
    require(root.is_dir() and not root.is_symlink(), "Invalid OpenSSL install root")
    files = {}
    for path in sorted(root.rglob("*")):
        name = path.relative_to(root).as_posix()
        if allowed(name):
            require(path.is_file() and not path.is_symlink()
                    and path.resolve().is_relative_to(root.resolve())
                    and path.stat().st_size <= MAX_BYTES, "Invalid OpenSSL input")
            files[name] = path.read_bytes()
    verify_files(files)
    manifest = {"schema": 1, "revision": revision, "run": run, "attempt": attempt,
                "version": VERSION, "source": SOURCE, "signature": SIGNATURE,
                "primary_key": FINGERPRINT, "signing_key": signer,
                "flags": FLAGS, "compiler": compiler,
                "files": {name: digest(blob) for name, blob in files.items()}}
    payload = files | {"openssl.json": json_bytes(manifest)}
    validate(payload, revision, run, attempt)
    stage.mkdir(parents=True, exist_ok=False)
    blob = make_zip(payload)
    require(len(blob) <= MAX_BYTES, "Oversized OpenSSL kit")
    (stage / "openssl-kit.zip").write_bytes(blob)
    print("OpenSSL producer receipt: " + json_bytes({
        "revision": revision, "run": run, "attempt": attempt, "source": SOURCE,
        "signing_key": signer, "compiler": compiler, "kit_sha256": digest(blob),
        "files": len(files)}).decode().strip())


def load_kit(revision, run, attempt, artifact_id, expected_digest):
    repo = os.environ["GITHUB_REPOSITORY"]
    expected_digest = expected_digest.removeprefix("sha256:")
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            and SHA.fullmatch(revision) and ID.fullmatch(run) and ID.fullmatch(attempt)
            and ID.fullmatch(artifact_id) and DIGEST.fullmatch(expected_digest),
            "Invalid OpenSSL artifact reference")
    prefix = f"/repos/{repo}/actions"
    rows = complete_list(data(f"{prefix}/runs/{run}/artifacts?per_page=100"), "artifacts")
    selected = [a for a in rows if a["name"] == f"openssl-windows-{attempt}"]
    require(len(selected) == 1 and selected[0]["id"] == int(artifact_id)
            and selected[0]["expired"] is False
            and selected[0]["digest"] == "sha256:" + expected_digest,
            "Missing, expired, wrong-run or wrong-digest OpenSSL artifact")
    with request(f"{prefix}/artifacts/{artifact_id}/zip") as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https",
                "Non-HTTPS provider storage")
        blob = response.read(MAX_BYTES + 1)
    require(len(blob) <= MAX_BYTES and digest(blob) == expected_digest,
            "OpenSSL provider ZIP digest mismatch")
    outer = read_zip(blob)
    require(set(outer) == {"openssl-kit.zip"}, "Unexpected OpenSSL provider ZIP inventory")
    manifest, files = validate(read_zip(outer["openssl-kit.zip"]), revision, run, attempt)
    return manifest, files, digest(outer["openssl-kit.zip"])


def consume(artifact_id, expected_digest, destination):
    revision, run, attempt = context()
    provider_run = os.environ.get("UE_OPENSSL_PROVIDER_RUN", run)
    provider_attempt = os.environ.get("UE_OPENSSL_PROVIDER_ATTEMPT", attempt)
    require(ID.fullmatch(provider_run) and ID.fullmatch(provider_attempt),
            "Invalid OpenSSL provider identity")
    if provider_run == run:
        require(provider_attempt == attempt, "Wrong same-run provider attempt")
    else:
        from openssl_shared import verify_provider
        verify_provider(provider_run, provider_attempt, artifact_id,
                        "sha256:" + expected_digest.removeprefix("sha256:"))
    manifest, files, kit_digest = load_kit(revision, provider_run, provider_attempt,
                                          artifact_id, expected_digest)
    write_tree(destination, files)
    print("OpenSSL consumer receipt: " + json_bytes({
        "revision": revision, "run": run, "attempt": attempt,
        "provider_run": provider_run, "provider_attempt": provider_attempt,
        "artifact": int(artifact_id),
        "sha256": expected_digest.removeprefix("sha256:"), "kit_sha256": kit_digest,
        "source": manifest["source"], "signing_key": manifest["signing_key"],
        "compiler": manifest["compiler"], "files": len(files)}).decode().strip())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    source = sub.add_parser("source")
    source.add_argument("tarball", type=Path)
    source.add_argument("signature", type=Path)
    signature = sub.add_parser("signature")
    signature.add_argument("status", type=Path)
    producer = sub.add_parser("prepare")
    producer.add_argument("root", type=Path)
    producer.add_argument("stage", type=Path)
    producer.add_argument("compiler")
    producer.add_argument("status", type=Path)
    consumer = sub.add_parser("consume")
    consumer.add_argument("artifact_id")
    consumer.add_argument("digest")
    consumer.add_argument("destination", type=Path)
    args = parser.parse_args()
    if args.command == "source":
        check_source(args.tarball, args.signature)
    elif args.command == "signature":
        print("Verified OpenSSL release signing key: " + check_signature(
            args.status.read_text(encoding="utf-8-sig")))
    elif args.command == "prepare":
        prepare(args.root, args.stage, args.compiler, args.status)
    else:
        consume(args.artifact_id, args.digest, args.destination)


if __name__ == "__main__":
    main()
