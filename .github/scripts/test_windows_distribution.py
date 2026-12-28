"""Positive and negative controls for exact same-run SDK handoff."""
import json
import unittest
import zipfile
import io

import windows_distribution as stage

REVISION = "a" * 40


class HandoffTests(unittest.TestCase):
    version = "0.6.0"

    def setUp(self):
        meta = ("\n".join(f"{key}={value}" for key, value in {
            "product": "Universal Engine", "version": self.version, "source_revision": REVISION,
            "source_state": "clean", "source_metadata_scope": "configure-time snapshot",
            "system": "Windows", "system_version": "10", "architecture": "x64",
            "configuration": "Release", "compiler": "MSVC", "compiler_version": "19.52",
            "cmake_version": "4.5", "cpp_standard": "23", "library_type": "static"
        }.items()) + "\n").encode()
        runtime = {stage.META: meta, "bin/universal-engine.exe": b"app"}
        runtime["bin/universal-engine-host.exe"] = b"host"
        sdk = {stage.META: meta, "lib/ue_core.lib": b"lib"}
        complete = {**runtime, **sdk}
        complete["share/UniversalEngine/capacity/universal-engine-capacity-host.exe"] = b"fixture"
        complete["share/UniversalEngine/capacity/ue_capacity_external.exe"] = b"fixture"
        complete["share/UniversalEngine/capacity/ue_capacity_native.dll"] = b"fixture"
        complete["share/UniversalEngine/examples/host/receipt-plan.json"] = b"fixture"
        complete["share/UniversalEngine/examples/host/receipt-request.json"] = b"fixture"
        self.payload = {}
        for role, files in (("runtime", runtime), ("sdk", sdk), ("complete", complete)):
            name = stage.archive_name(self.version, role)
            archive = stage.make_zip(files)
            self.payload[name] = archive
            self.payload[name + ".sha256"] = f"{stage.digest(archive)}  {name}\n".encode()
        self.payload["installed-sdk.zip"] = stage.make_zip(sdk)
        self.manifest = {"schema": 1, "revision": REVISION, "run": "17", "attempt": "1",
                         "version": self.version, "toolchain": {"cl": "test"}}
        self.files = self.sign(self.payload)

    def sign(self, payload):
        manifest = dict(self.manifest, members={n: stage.digest(b) for n, b in payload.items()})
        return {**payload, "stage.json": stage.json_bytes(manifest)}

    def test_exact_stage(self):
        manifest, payload, roles = stage.validate_stage(self.files, REVISION, "17", "1")
        self.assertEqual(len(payload), 6)
        self.assertEqual(roles["installed"], roles["sdk"])
        self.assertEqual(manifest["version"], self.version)

    def test_host_membership(self):
        for role in ("runtime", "sdk", "complete"):
            name = stage.archive_name(self.version, role)
            members = stage.read_zip(self.payload[name])
            if role == "complete":
                del members["share/UniversalEngine/capacity/ue_capacity_native.dll"]
            elif role == "runtime":
                del members["bin/universal-engine-host.exe"]
            else:
                members["bin/universal-engine-host.exe"] = b"host"
            blob = stage.make_zip(members)
            payload = {**self.payload, name: blob, name + ".sha256": f"{stage.digest(blob)}  {name}\n".encode()}
            if role == "sdk":
                payload["installed-sdk.zip"] = blob
            with self.subTest(role=role), self.assertRaises(ValueError):
                stage.validate_stage(self.sign(payload), REVISION, "17", "1")

    def test_wrong_identity(self):
        for args in (("b" * 40, "17", "1"), (REVISION, "18", "1"), (REVISION, "17", "2")):
            with self.assertRaises(ValueError):
                stage.validate_stage(self.files, *args)

    def test_corrupt_missing_and_extra(self):
        for name in self.payload:
            for changed in ({**self.files, name: b"bad"},
                            {n: b for n, b in self.files.items() if n != name}):
                with self.assertRaises((ValueError, KeyError)):
                    stage.validate_stage(changed, REVISION, "17", "1")
        with self.assertRaises(ValueError):
            stage.validate_stage(self.sign({**self.payload, "extra": b"x"}), REVISION, "17", "1")

    def test_resealed_wrong_installed_bytes(self):
        wrong = self.sign({**self.payload, "installed-sdk.zip": stage.make_zip({"x": b"bad"})})
        with self.assertRaises(ValueError):
            stage.validate_stage(wrong, REVISION, "17", "1")

    def test_resealed_wrong_sidecar_and_profile(self):
        name = stage.archive_name(self.version, "complete")
        wrong = self.sign({**self.payload, name + ".sha256": b"bad"})
        with self.assertRaises(ValueError):
            stage.validate_stage(wrong, REVISION, "17", "1")
        archive = self.payload[stage.archive_name(self.version, "sdk")]
        wrong = self.sign({**self.payload, name: archive,
                           name + ".sha256": f"{stage.digest(archive)}  {name}\n".encode()})
        with self.assertRaises(ValueError):
            stage.validate_stage(wrong, REVISION, "17", "1")

    def test_unsafe_zip(self):
        for name in ("../escape", "/absolute", "C:/file", "a\\b", "AUX.txt", "a/../b", "a."):
            with self.subTest(name=name), self.assertRaises(ValueError):
                stage.read_zip(stage.make_zip({name: b"x"}))
        for files in ({"A": b"x", "a": b"y"}, {"a": b"x", "a/b": b"y"}):
            with self.assertRaises(ValueError):
                stage.read_zip(stage.make_zip(files))
        stream = io.BytesIO()
        with zipfile.ZipFile(stream, "w") as archive:
            link = zipfile.ZipInfo("link")
            link.external_attr = 0o120777 << 16
            archive.writestr(link, "target")
        with self.assertRaises(ValueError):
            stage.read_zip(stream.getvalue())

    def test_consumer_gate(self):
        manifest = json.loads(self.files["stage.json"])
        jobs = [{"name": f"Distribution work / Windows / MSVC / {role}", "id": index,
                 "status": "completed", "conclusion": "success",
                 "steps": [{"name": "Qualify staged SDK", "conclusion": "success"}]}
                for index, role in enumerate(stage.ROLES, 1)]
        def logs(jid):
            row = stage.receipt(stage.ROLES[jid - 1], "22", "b" * 64, manifest)
            return "2026-12-25T00:00:00.1Z " + stage.RECEIPT + json.dumps(row)
        stage.require_consumers(jobs, logs, "22", "b" * 64, manifest)
        for changed in (jobs[:-1], [jobs[0], jobs[0], jobs[2]],
                        [dict(jobs[0], conclusion="skipped"), *jobs[1:]],
                        [dict(jobs[0], steps=[]), *jobs[1:]]):
            with self.assertRaises(ValueError):
                stage.require_consumers(changed, logs, "22", "b" * 64, manifest)
        for bad in (lambda jid: logs(1), lambda jid: logs(jid) + "\n" + logs(jid),
                    lambda jid: logs(jid).replace("b" * 64, "c" * 64)):
            with self.assertRaises(ValueError):
                stage.require_consumers(jobs, bad, "22", "b" * 64, manifest)

    def test_invalid_release_identities(self):
        for identity in ("1.0.0-rc.0", "1.0.0-rc.01", "1.0.0-rc.1/extra", "1.0.0-rc", "1.0.0+build"):
            with self.subTest(identity=identity), self.assertRaises(ValueError):
                stage.archive_name(identity, "sdk")


class ReleaseCandidateTests(HandoffTests):
    version = "1.0.0-rc.1"


if __name__ == "__main__":
    unittest.main()
