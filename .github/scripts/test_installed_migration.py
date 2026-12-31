"""Controls for the Task 118 release pin and provisioning boundary."""
import io
import unittest
from unittest.mock import patch

import qualify_installed_applications
import probe_installed_hosts
import qualify_installed_migration as migration


class Response(io.BytesIO):
    def geturl(self):
        return "https://example.invalid/fixture"


class MigrationTests(unittest.TestCase):
    def setUp(self):
        self.env = {
            "GITHUB_ACTIONS": "true", "RUNNER_ENVIRONMENT": "github-hosted",
            "GITHUB_REPOSITORY": migration.REPOSITORY, "UE_QUALIFY_REMOTE": "ON",
            "GITHUB_EVENT_NAME": "pull_request",
        }
        self.event = {"pull_request": {
            "head": {"repo": {"full_name": migration.REPOSITORY}, "ref": migration.BRANCH},
            "base": {"ref": "main"},
        }}

    def test_exact_pr_and_push(self):
        self.assertTrue(migration.authorized(self.env, self.event))
        env = dict(self.env, GITHUB_EVENT_NAME="push", GITHUB_REF="refs/heads/main")
        event = {"forced": False, "head_commit": {"message": migration.TITLE}}
        self.assertTrue(migration.authorized(env, event))
        event["forced"] = True
        self.assertFalse(migration.authorized(env, event))

    def test_refuse_untrusted_scope(self):
        for key in ("GITHUB_ACTIONS", "RUNNER_ENVIRONMENT", "GITHUB_REPOSITORY", "UE_QUALIFY_REMOTE"):
            self.assertFalse(migration.authorized(dict(self.env, **{key: "wrong"}), self.event))
        self.event["pull_request"]["head"]["repo"]["full_name"] = "other/repo"
        self.assertFalse(migration.authorized(self.env, self.event))

    def test_branch_and_base_refusal(self):
        head = self.event["pull_request"]["head"]
        head["ref"] = "dev/unrelated"
        self.assertFalse(migration.authorized(self.env, self.event))
        head["ref"] = migration.BRANCH
        self.event["pull_request"]["base"]["ref"] = "other"
        self.assertFalse(migration.authorized(self.env, self.event))
        self.assertFalse(migration.authorized(dict(self.env, GITHUB_EVENT_NAME="workflow_dispatch"), {}))

    def test_published_and_candidate_names(self):
        self.assertEqual(migration.PUBLISHED_VERSION, "1.2.0")
        self.assertEqual(migration.VERSION, "1.3.0")
        self.assertTrue(migration.RELEASE.endswith("/download/v1.2.0/"))
        for compiler, system, extension in (("gcc", "linux", "tar.gz"), ("msvc", "windows", "zip")):
            for version in (migration.PUBLISHED_VERSION, migration.VERSION):
                prefix = f"universal-engine-{version}-{system}-x64-{compiler}-release-"
                for profile in ("runtime", "sdk"):
                    self.assertEqual(migration.archive_name(compiler, profile, version),
                                     prefix + profile + "." + extension)
                self.assertEqual(qualify_installed_applications.archive_name(compiler, version),
                                 prefix + "applications." + extension)

    def test_previous_profile_refuses_candidate_metadata(self):
        import windows_distribution as windows
        with (patch.object(migration, "download_exact", return_value=b"fixture") as download,
              patch.object(windows, "read_zip", return_value={windows.META: b"metadata"}),
              patch.object(windows, "metadata", return_value={"version": migration.VERSION}) as info):
            with self.assertRaisesRegex(ValueError, "Wrong published profile identity"):
                migration.previous_profile("msvc", "sdk", migration.SDK_BASELINE)
            digest, size = migration.SDK_BASELINE["msvc"]
            download.assert_called_once_with("universal-engine-1.2.0-windows-x64-msvc-release-sdk.zip",
                                             size, digest)
            info.assert_called_once_with(b"metadata", migration.PREVIOUS)

    def test_previous_tasks_cannot_provision(self):
        env = dict(self.env, GITHUB_EVENT_NAME="push", GITHUB_REF="refs/heads/main")
        for branch, title in (("dev/task-117-installation-migration", "Task 117 — Installation and migration"),
                              ("dev/task-116-security-resources", "Task 116 — Security and resources")):
            self.event["pull_request"]["head"]["ref"] = branch
            self.assertFalse(migration.authorized(self.env, self.event))
            event = {"forced": False, "head_commit": {"message": title}}
            self.assertFalse(migration.authorized(env, event))

    def test_installed_peer_outcomes_and_effect_limits(self):
        probe = probe_installed_hosts
        outcomes = {
            "wrong-pin": "tls-refused", "wrong-trust": "tls-refused", "version": "session-refused",
            "stale": "session-refused", "no-grant": "not-dispatched", "revoked": "indeterminate",
            "quota": "confirmed-42-twice-then-refused", "good": "confirmed-42",
            "invocation-denial": "not-dispatched", "disconnect": "indeterminate",
            "restart": "indeterminate", "idle": "idle-no-request", "cancel": "not-dispatched",
            "partition": "not-dispatched",
        }
        self.assertEqual(set(probe.CASES), set(outcomes))
        self.assertEqual(len(probe.CASES), 18)
        for role in ("server", "client"):
            total = 0
            for case in probe.CASES:
                value = outcomes[case]
                effects = 0
                if role == "server":
                    if case == "restart":
                        value = "terminated-after-effect"
                    effects = 2 if case == "quota" else int(case in ("good", "disconnect", "restart"))
                total += effects
                prefix = f"{role} {case} {value} effects="
                probe.check_result(role, case, prefix + str(effects))
                with self.assertRaises(probe.Refusal):
                    probe.check_result(role, case, prefix + str(effects + 1))
            self.assertEqual(total, 8 if role == "server" else 0)
        probe.check_result("server", "wrong-pin", "server wrong-pin session-refused effects=0")
        with self.assertRaises(probe.Refusal):
            probe.check_result("client", "wrong-pin", "client wrong-pin session-refused effects=0")

    def test_release_identity_refusal_before_io(self):
        with patch.object(migration, "urlopen") as request:
            for name in ("../fixture.zip", "sub/fixture.zip", ""):
                with self.assertRaises(ValueError):
                    migration.download_exact(name, 1, "a" * 64)
            with self.assertRaises(ValueError):
                migration.download_exact("fixture.zip", 1, "not-a-digest")
            request.assert_not_called()

    def test_installed_trial_imports_are_passive(self):
        self.assertEqual(qualify_installed_applications.VERSION, migration.VERSION)
        self.assertIn("partition", probe_installed_hosts.CASES)
        self.assertIn("restart", probe_installed_hosts.CASES)

    def test_windows_preflight_diagnostics_are_closed(self):
        args = ("192.168.10.1", 24, 45000, "fixture", 123)
        with patch.object(probe_installed_hosts, "observe_windows_listener", return_value=b"ok"):
            probe_installed_hosts.verify_windows_listener(*args)
        for status in (b"interface-count", b"interface-prefix", b"interface-kind",
                       b"rule-conflict", b"firewall-query-failed", b"listener-count",
                       b"listener-address", b"listener-port", b"listener-query-failed",
                       b"interface-query-failed"):
            with patch.object(probe_installed_hosts, "observe_windows_listener", return_value=status):
                with self.assertRaisesRegex(probe_installed_hosts.Refusal, status.decode()):
                    probe_installed_hosts.verify_windows_listener(*args)
        with patch.object(probe_installed_hosts, "observe_windows_listener", return_value=b"raw private value"):
            with self.assertRaisesRegex(probe_installed_hosts.Refusal, "unexpected-observation") as refusal:
                probe_installed_hosts.verify_windows_listener(*args)
            self.assertNotIn("raw private value", str(refusal.exception))

    def test_windows_preflight_script_transport(self):
        import subprocess
        args = ("192.168.10.1", 24, 45000, "ue118-" + "a" * 32, 123)
        with patch.object(probe_installed_hosts.subprocess, "run",
                          return_value=subprocess.CompletedProcess([], 0, b"ok\r\n", b"")) as call:
            self.assertEqual(probe_installed_hosts.observe_windows_listener(*args), b"ok")
            command = call.call_args.args[0]
            self.assertEqual(command[:4], ["powershell.exe", "-NoProfile", "-NonInteractive", "-File"])
            self.assertTrue(command[4].endswith("installed_private_listener.ps1"))
            self.assertEqual(command[5:], ["-HostAddress", args[0], "-PrefixLength", "24",
                                          "-ListenerPort", "45000", "-RuleName", args[3],
                                          "-PeerProcessId", "123"])
        for code, output, error, category in (
            (1, b"", b"ParserError private-value", "shell-parser"),
            (1, b"", b"ParameterBindingException private-value", "shell-parameter-binding"),
            (1, b"", b"private-value", "shell-exit"),
            (0, b"ok", b"private-value", "shell-exit"),
        ):
            with patch.object(probe_installed_hosts.subprocess, "run",
                              return_value=subprocess.CompletedProcess([], code, output, error)):
                with self.assertRaisesRegex(probe_installed_hosts.Refusal, category) as refusal:
                    probe_installed_hosts.observe_windows_listener(*args)
                self.assertNotIn("private-value", str(refusal.exception))

    def test_windows_sessions_preserves_network_prefix(self):
        import base64
        from contextlib import nullcontext
        import hashlib
        import os
        from pathlib import Path
        from types import SimpleNamespace
        import windows_distribution

        class BoundaryReached(Exception):
            pass

        probe = probe_installed_hosts
        certificate = b"-----BEGIN CERTIFICATE-----\nQQ==\n-----END CERTIFICATE-----\n"
        raw = bytes(32) + bytes([1]) * 32 + bytes([2]) * 32 + (45000).to_bytes(2, "big") + certificate
        remote = bytes(32) + bytes([3]) * 32 + bytes([4]) * 32 + bytes(2) + certificate
        linux = b"\x7fELF fixture"
        peer = SimpleNamespace(stdin=io.BytesIO())
        name = "ue118-" + "a" * 32
        reads = ["ready", hashlib.sha256(linux).hexdigest(),
                 base64.b64encode(remote).decode("ascii")]
        env = {"GITHUB_SHA": "a" * 40, "STAGE_ID": "1234", "STAGE_DIGEST": "b" * 64}
        with (patch.dict(os.environ, env),
              patch.object(windows_distribution, "metadata", return_value={"version": migration.VERSION}),
              patch.object(Path, "read_bytes", side_effect=[b"metadata", b"MZ fixture", linux, b"MZ fixture"]),
              patch.object(probe, "consumer_binary", return_value=Path("fixture.exe")),
              patch.object(probe, "guest_path", return_value=Path("fixture-linux")),
              patch.object(probe, "receipt"),
              patch.object(probe, "send_line"),
              patch.object(probe, "read_line", side_effect=reads),
              patch.object(probe, "participant", return_value=nullcontext(
                  (SimpleNamespace(pid=123), Path("fixture"), raw))),
              patch.object(probe, "firewall", side_effect=BoundaryReached) as firewall):
            with self.assertRaises(BoundaryReached):
                probe.windows_sessions(peer, name, "192.168.10.1", "192.168.10.2", 24)
            firewall.assert_called_once()
            self.assertEqual(firewall.call_args.args[1:],
                             ("192.168.10.1", "192.168.10.2", 24, 45000, name, 123))
            self.assertIs(type(firewall.call_args.args[3]), int)

    def test_windows_sessions_rejects_noninteger_prefix_before_io(self):
        probe = probe_installed_hosts
        for prefix in ("24", True, 0, 33):
            with patch.object(probe, "consumer_binary") as binary:
                with self.assertRaisesRegex(probe.Refusal, "Invalid network prefix length"):
                    probe.windows_sessions(None, "", "", "", prefix)
                binary.assert_not_called()

    def test_exact_release_bytes_and_sidecar(self):
        name, blob = "fixture.zip", b"verified"
        digest = migration.digest(blob)
        sidecar = f"{digest}  {name}\n".encode()
        with patch.object(migration, "urlopen", side_effect=[Response(blob), Response(sidecar)]):
            self.assertEqual(migration.download_exact(name, len(blob), digest), blob)
        for wrong in (b"tampered", blob + b"x", blob[:-1]):
            with patch.object(migration, "urlopen", return_value=Response(wrong)):
                with self.assertRaises(ValueError):
                    migration.download_exact(name, len(blob), digest)
        with patch.object(migration, "urlopen", side_effect=[Response(blob), Response(sidecar + b"x")]):
            with self.assertRaises(ValueError):
                migration.download_exact(name, len(blob), digest)


if __name__ == "__main__":
    unittest.main()
