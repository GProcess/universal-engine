"""Linux TAR and same-run stage integrity controls."""
import io
import json
from pathlib import Path
import tarfile
import tempfile
import unittest

import linux_distribution as stage

REV = "a" * 40


def archive(files):
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w:gz") as tar:
        for name, (blob, mode) in files.items():
            entry = tarfile.TarInfo(name)
            entry.size, entry.mode = len(blob), mode
            tar.addfile(entry, io.BytesIO(blob))
    return stream.getvalue()


class LinuxStageTests(unittest.TestCase):
    version = "0.6.0"

    def setUp(self):
        meta = ("\n".join(f"{key}={value}" for key, value in {
            "product": "Universal Engine", "version": self.version, "source_revision": REV,
            "source_state": "clean", "source_metadata_scope": "configure-time snapshot",
            "system": "Linux", "system_version": "6", "architecture": "x64", "configuration": "Release",
            "compiler": "GNU", "compiler_version": "14", "cmake_version": "3.31",
            "cpp_standard": "23", "library_type": "static"
        }.items()) + "\n").encode()
        self.runtime = {stage.META: (meta, 0o644), "bin/universal-engine": (b"app", 0o755)}
        self.runtime["bin/universal-engine-host"] = (b"host", 0o755)
        self.sdk = {stage.META: (meta, 0o644), "lib/libue_core.a": (b"lib", 0o644)}
        complete = {**self.runtime, **self.sdk}
        complete["share/UniversalEngine/capacity/universal-engine-capacity-host"] = (b"fixture", 0o755)
        complete["share/UniversalEngine/capacity/ue_capacity_external"] = (b"fixture", 0o755)
        complete["share/UniversalEngine/capacity/libue_capacity_native.so"] = (b"fixture", 0o644)
        complete["share/UniversalEngine/examples/host/receipt-plan.json"] = (b"fixture", 0o644)
        complete["share/UniversalEngine/examples/host/receipt-request.json"] = (b"fixture", 0o644)
        self.payload = {}
        for role, files in (("runtime", self.runtime), ("sdk", self.sdk), ("complete", complete)):
            name = stage.archive_name(self.version, "gcc", role)
            self.payload[name] = archive(files)
            self.payload[name + ".sha256"] = f"{stage.digest(self.payload[name])}  {name}\n".encode()
        self.payload["installed-sdk.tar.gz"] = archive(self.sdk)
        self.manifest = {"schema": 1, "revision": REV, "run": "17", "attempt": "1",
                         "version": self.version, "compiler": "gcc", "toolchain": {"test": "test"}}

    def sign(self, payload):
        manifest = dict(self.manifest, members={n: stage.digest(b) for n, b in payload.items()})
        return {**payload, "stage.json": stage.json_bytes(manifest)}

    def test_exact_stage_and_mode(self):
        _, payload, roles = stage.validate_stage(self.sign(self.payload), REV, "17", "1", "gcc")
        self.assertEqual(len(payload), 6)
        self.assertEqual(roles["installed"], self.sdk)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "prefix"
            stage.extract_verified(root, roles["complete"])
            self.assertEqual((root / "bin/universal-engine").stat().st_mode & 0o777, 0o755)
            self.assertEqual((root / "lib/libue_core.a").stat().st_mode & 0o777, 0o644)

    def test_host_membership_and_mode(self):
        for role, files in (("complete", {**self.runtime, **self.sdk}),
                            ("runtime", {k: v for k, v in self.runtime.items() if not k.endswith("-host")}),
                            ("sdk", {**self.sdk, "bin/universal-engine-host": (b"host", 0o755)}),
                            ("runtime", {**self.runtime, "bin/universal-engine-host": (b"host", 0o644)})):
            name = stage.archive_name(self.version, "gcc", role)
            blob = archive(files)
            payload = {**self.payload, name: blob, name + ".sha256": f"{stage.digest(blob)}  {name}\n".encode()}
            if role == "sdk":
                payload["installed-sdk.tar.gz"] = blob
            with self.subTest(role=role), self.assertRaises(ValueError):
                stage.validate_stage(self.sign(payload), REV, "17", "1", "gcc")

    def test_wrong_identity_and_corruption(self):
        files = self.sign(self.payload)
        for args in (("b" * 40, "17", "1", "gcc"), (REV, "18", "1", "gcc"),
                     (REV, "17", "2", "gcc"), (REV, "17", "1", "clang")):
            with self.assertRaises(ValueError):
                stage.validate_stage(files, *args)
        for name in self.payload:
            with self.assertRaises(ValueError):
                stage.validate_stage({**files, name: b"bad"}, REV, "17", "1", "gcc")

    def test_bad_tar_paths_types_and_modes(self):
        for name in ("../escape", "/absolute", "a\\b", "a/../b", "a.", "a\nb"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                stage.read_tar(archive({name: (b"x", 0o644)}))
        for mode in (0o644, 0o4755, 0o777):
            with self.assertRaises(ValueError):
                stage.read_tar(archive({"bin/universal-engine": (b"x", mode)}))
        for files in ({"A": (b"x", 0o644), "a": (b"x", 0o644)},
                      {"a": (b"x", 0o644), "a/b": (b"x", 0o644)}):
            with self.assertRaises(ValueError):
                stage.read_tar(archive(files))
        for kind in (tarfile.SYMTYPE, tarfile.LNKTYPE, tarfile.CHRTYPE, tarfile.FIFOTYPE):
            stream = io.BytesIO()
            with tarfile.open(fileobj=stream, mode="w:gz") as tar:
                entry = tarfile.TarInfo("link")
                entry.type, entry.linkname = kind, "outside"
                tar.addfile(entry)
            with self.assertRaises(ValueError):
                stage.read_tar(stream.getvalue())

    def test_resealed_wrong_payload(self):
        wrong = self.sign({**self.payload, "installed-sdk.tar.gz": archive({"extra": (b"x", 0o644)})})
        with self.assertRaises(ValueError):
            stage.validate_stage(wrong, REV, "17", "1", "gcc")
        name = stage.archive_name(self.version, "gcc", "complete")
        wrong = self.sign({**self.payload, name: archive(self.sdk),
                           name + ".sha256": f"{stage.digest(archive(self.sdk))}  {name}\n".encode()})
        with self.assertRaises(ValueError):
            stage.validate_stage(wrong, REV, "17", "1", "gcc")

    def test_consumer_identity(self):
        manifest = json.loads(self.sign(self.payload)["stage.json"])
        jobs = [{"name": f"Distribution work / Linux / GCC / {role}", "id": index,
                 "status": "completed", "conclusion": "success",
                 "steps": [{"name": "Qualify staged SDK", "conclusion": "success"}]}
                for index, role in enumerate(stage.ROLES, 1)]
        def logs(jid):
            row = stage.receipt(stage.ROLES[jid - 1], "22", "b" * 64, manifest)
            return "2026-12-25T00:00:00.1Z " + stage.RECEIPT + json.dumps(row)
        stage.require_consumers(jobs, logs, "22", "b" * 64, manifest)
        for wrong in (jobs[:-1], [jobs[0], jobs[0], jobs[2]],
                      [dict(jobs[0], conclusion="failure"), *jobs[1:]],
                      [dict(jobs[0], name=jobs[0]["name"].replace("GCC", "Clang")), *jobs[1:]]):
            with self.assertRaises(ValueError):
                stage.require_consumers(wrong, logs, "22", "b" * 64, manifest)
        with self.assertRaises(ValueError):
            stage.require_consumers(jobs, lambda jid: logs(jid).replace('"gcc"', '"clang"'), "22", "b" * 64, manifest)

    def test_invalid_release_identities(self):
        for identity in ("1.0.0-rc.0", "1.0.0-rc.01", "1.0.0-rc.1/extra", "1.0.0-rc", "1.0.0+build"):
            with self.subTest(identity=identity), self.assertRaises(ValueError):
                stage.archive_name(identity, "gcc", "sdk")


class ReleaseCandidateTests(LinuxStageTests):
    version = "1.0.0-rc.1"


if __name__ == "__main__":
    unittest.main()
