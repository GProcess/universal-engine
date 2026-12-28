"""Positive and negative controls for exact-candidate OpenSSL sharing."""
import unittest
from unittest.mock import patch

import openssl_shared as shared


class SharedOpenSSLTests(unittest.TestCase):
    def setUp(self):
        self.base, self.head, self.revision = "a" * 40, "b" * 40, "c" * 40
        self.identity = {"revision": self.revision, "base": self.base, "head": self.head,
                         "event": "pull_request", "branch": "dev/test", "repo_id": 7}
        self.run = {"id": 8, "path": shared.PRIMARY, "event": "pull_request",
                    "head_sha": self.head, "head_branch": "dev/test",
                    "repository": {"id": 7}, "head_repository": {"id": 7},
                    "run_attempt": 1, "status": "in_progress", "conclusion": None}
        self.artifact = {"id": 17, "name": "openssl-windows-1", "expired": False,
                         "digest": "sha256:" + "d" * 64}
        self.log = (f"2026-12-28T12:00:00.123Z Impact: full; policy change; "
                    f"base={self.base}; candidate={self.revision}\n")
        def job(name, number, steps):
            return {"name": name, "id": number, "status": "completed", "conclusion": "success",
                    "steps": [{"name": s, "status": "completed", "conclusion": "success"}
                              for s in steps]}
        self.jobs = [
            job(shared.IMPACT, 9, ["Test impact policy", "Classify exact candidate"]),
            job(shared.PRODUCER, 10, ["Authenticate source and build shared OpenSSL",
                                     "Upload authenticated-source qualification kit"]),
        ]

    def test_exact_checkout(self):
        event = {"number": 11, "pull_request": {
            "head": {"ref": "dev/test", "sha": self.head, "repo": {"id": 7}},
            "base": {"ref": "main", "sha": self.base, "repo": {"id": 7}}}}
        args = (self.revision, "pull_request", event, "refs/pull/11/merge", 7)
        self.assertEqual(shared.checkout_identity(*args, [self.base, self.head]), self.identity)
        for parents in ([self.head, self.base], [self.base], [self.base, "d" * 40]):
            with self.assertRaises(ValueError):
                shared.checkout_identity(*args, parents)
        with self.assertRaises(ValueError):
            shared.checkout_identity(self.revision, "workflow_dispatch", {}, "", 7, [])
        push = {"ref": "refs/heads/main", "before": self.base, "after": self.head, "forced": False}
        self.assertEqual(shared.checkout_identity(self.head, "push", push, push["ref"], 7,
                                                  [self.base])["revision"], self.head)
        with self.assertRaises(ValueError):
            shared.checkout_identity(self.head, "push", push | {"forced": True}, push["ref"], 7,
                                     [self.base])

    def test_primary_discovery(self):
        def find(rows):
            with patch.object(shared, "data", return_value={"total_count": len(rows),
                                                           "workflow_runs": rows}):
                return shared.primary_run("/actions", self.identity, 99)
        self.assertIsNone(find([]))
        self.assertEqual(find([self.run]), self.run)
        for changed in ({"head_sha": "f" * 40}, {"event": "push"}, {"path": "other.yml"},
                        {"head_repository": {"id": 44}}):
            self.assertIsNone(find([self.run | changed]))
        for rows in ([self.run, self.run | {"id": 9}], [self.run | {"run_attempt": 2}],
                     [self.run | {"conclusion": "cancelled"}]):
            with self.assertRaises(ValueError):
                find(rows)

    def test_live_inventory_refusal(self):
        for key in ("workflow_runs", "jobs", "artifacts"):
            with patch.object(shared, "data", return_value={"total_count": 2, key: [{}]}):
                with self.assertRaises(shared.PendingInventory):
                    shared.live_list("/provider", key)
            for payload in ({"total_count": 101, key: []},
                            {"total_count": 0, key: [{}]},
                            {"total_count": True, key: [{}]},
                            {"total_count": 1, key: "x"}):
                with patch.object(shared, "data", return_value=payload):
                    with self.assertRaises(ValueError) as error:
                        shared.live_list("/provider", key)
                    self.assertNotIsInstance(error.exception, shared.PendingInventory)
            with patch.object(shared, "data", return_value={"total_count": 1, key: [{}]}):
                self.assertEqual(shared.live_list("/provider", key), [{}])

    def test_consumer_retries_only_pending_inventory(self):
        receipt = ("8", "1", "17", self.artifact["digest"])
        pending = shared.PendingInventory("jobs not yet visible")
        with patch.object(shared, "candidate", return_value=("/actions", self.identity, 99)), \
             patch.object(shared, "primary_run", return_value=self.run), \
             patch.object(shared, "inspect", side_effect=[pending, receipt]) as inspect, \
             patch.object(shared.time, "sleep") as sleep:
            shared.verify_provider(*receipt)
            self.assertEqual(inspect.call_count, 2)
            sleep.assert_called_once_with(5)
        with patch.object(shared, "candidate", return_value=("/actions", self.identity, 99)), \
             patch.object(shared, "primary_run", return_value=self.run), \
             patch.object(shared, "inspect", side_effect=pending), \
             patch.object(shared.time, "monotonic", side_effect=[0, 60]), \
             patch.object(shared.time, "sleep") as sleep:
            with self.assertRaises(shared.PendingInventory):
                shared.verify_provider(*receipt)
            sleep.assert_not_called()
        with patch.object(shared, "candidate", return_value=("/actions", self.identity, 99)), \
             patch.object(shared, "primary_run", return_value=self.run), \
             patch.object(shared, "inspect", side_effect=ValueError("ambiguous job")), \
             patch.object(shared.time, "sleep") as sleep:
            with self.assertRaisesRegex(ValueError, "ambiguous"):
                shared.verify_provider(*receipt)
            sleep.assert_not_called()

    def test_primary_impact(self):
        shared.verify_impact(self.log, self.identity)
        for log in ("", self.log + self.log, self.log.replace(self.base, self.head),
                    self.log.replace(self.revision, self.head), self.log.replace("full", "equivalent")):
            with self.assertRaises(ValueError):
                shared.verify_impact(log, self.identity)

    def inspect(self, jobs, artifacts, log=None):
        def data(path):
            rows, key = (jobs, "jobs") if "/jobs?" in path else (artifacts, "artifacts")
            return {"total_count": len(rows), key: rows}
        with patch.object(shared, "data", side_effect=data), \
             patch.object(shared, "impact_log", return_value=self.log if log is None else log):
            return shared.inspect("/actions", self.identity, self.run)

    def test_exact_artifact_and_jobs(self):
        self.assertEqual(self.inspect(self.jobs, [self.artifact]),
                         ("8", "1", "17", self.artifact["digest"]))
        self.assertIsNone(self.inspect(self.jobs[:1], []))
        self.assertIsNone(self.inspect(self.jobs, []))
        for jobs in ([self.jobs[0], self.jobs[1] | {"conclusion": "failure"}],
                     [self.jobs[0], self.jobs[1] | {"steps": []}],
                     [self.jobs[0], self.jobs[1], self.jobs[1]]):
            with self.assertRaises(ValueError):
                self.inspect(jobs, [self.artifact])
        for artifacts in ([self.artifact | {"expired": True}],
                          [self.artifact | {"digest": "invalid"}],
                          [self.artifact, self.artifact]):
            with self.assertRaises(ValueError):
                self.inspect(self.jobs, artifacts)
        with self.assertRaises(ValueError):
            self.inspect(self.jobs, [self.artifact], self.log.replace(self.revision, self.base))

    def test_consumer_rechecks_exact_receipt(self):
        receipt = ("8", "1", "17", self.artifact["digest"])
        with patch.object(shared, "candidate", return_value=("/actions", self.identity, 99)), \
             patch.object(shared, "primary_run", return_value=self.run), \
             patch.object(shared, "inspect", return_value=receipt):
            shared.verify_provider(*receipt)
            for args in (("9", *receipt[1:]), ("8", "2", *receipt[2:]),
                         ("8", "1", "18", receipt[3]), (*receipt[:3], "sha256:" + "f" * 64)):
                with self.assertRaises(ValueError):
                    shared.verify_provider(*args)


if __name__ == "__main__":
    unittest.main()
