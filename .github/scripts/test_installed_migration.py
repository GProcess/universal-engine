"""Controls for the Task 117 release pin and provisioning boundary."""
import io
import unittest
from unittest.mock import patch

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
