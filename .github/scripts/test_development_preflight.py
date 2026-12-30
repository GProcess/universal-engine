"""Positive and negative controls for the development-only preflight."""
import copy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import development_preflight as dev


def change(path, old="100644", new="100644", status="M"):
    return old, new, status, path


class DevelopmentPreflightTests(unittest.TestCase):
    def test_profiles(self):
        for path, expected in (
                ("development/WORKFLOW.md", "policy"),
                (".github/scripts/test_impact.py", "policy"),
                (".github/scripts/benchmark_shards.py", "allocation"),
                ("src/interop/BoundedData.hpp", "boundary"),
                ("tests/BoundedDataTests.cpp", "boundary"),
                ("benchmarks/BoundaryBenchmarks.cpp", "boundary"),
                ("app/host/Checkpoint.cpp", "host"),
                ("app/host/CheckpointRecord.hpp", "host"),
                ("tests/HostCheckpointTests.cmake", "host"),
                ("app/host/Commands.cpp", "broad"),
                ("cmake/Qualification.cmake", "broad"),
                ("cmake/Benchmarks.cmake", "broad"),
                (".github/workflows/development-preflight.yml", "broad"),
                ("src/new.cpp", "broad"), ("unknown.txt", "broad")):
            with self.subTest(path=path):
                self.assertEqual(dev.classify([change(path)]), expected)
        self.assertEqual(dev.classify([change("docs/new.md", "000000", status="A"),
                                       change("src/interop/BoundedData.hpp")]), "boundary")
        self.assertEqual(dev.classify([change(".github/scripts/benchmark_shards.py"),
                                       change("src/interop/BoundedData.hpp")]), "broad")

    def test_host_scope_widens(self):
        self.assertEqual(dev.classify([change("app/host/Checkpoint.cpp"),
                                       change("tests/HostCheckpointTests.cmake")]), "host")
        self.assertEqual(dev.classify([change("app/host/Checkpoint.cpp"),
                                       change("app/host/Commands.cpp")]), "broad")
        self.assertEqual(dev.classify([change("app/host/Checkpoint.cpp"),
                                       change("src/interop/BoundedData.hpp")]), "broad")

    def test_service_diagnostic_selection(self):
        for path in dev.SERVICE_INPUTS:
            with self.subTest(path=path):
                self.assertTrue(dev.service_diagnostic([change(path)]))
                self.assertEqual(dev.classify([change(path)]), "broad")
        self.assertTrue(dev.service_diagnostic([change("app/host/Service.cpp"),
                                                change("src/new.cpp")]))
        self.assertFalse(dev.service_diagnostic([change("app/host/Checkpoint.cpp")]))
        self.assertFalse(dev.service_diagnostic([change(".github/workflows/ci.yml")]))
        self.assertFalse(dev.service_diagnostic([change("docs/new.md")]))

    def test_push_identity(self):
        repository, head = "owner/project", "a" * 40
        ref = dev.PREFLIGHT_REF + "task"
        event = {"ref": ref, "after": head, "deleted": False, "forced": False,
                 "repository": {"full_name": repository}}
        self.assertEqual(dev.validate_event(head, "push", ref, repository, event),
                         "dev/preflight/task")
        cache_event = dict(event, ref=dev.CACHE_REF)
        self.assertEqual(dev.validate_event(head, "push", dev.CACHE_REF, repository, cache_event),
                         "dev/ci-cache-experiment")
        for bad in (dict(event, after="b" * 40), dict(event, ref="refs/heads/main"),
                    dict(event, forced=True), dict(event, deleted=True),
                    dict(event, repository={"full_name": "other/project"}), {}):
            with self.subTest(event=bad), self.assertRaises(ValueError):
                dev.validate_event(head, "push", ref, repository, bad)
        for name, branch in (("pull_request", ref), ("push", "refs/heads/dev/task"),
                             ("push", dev.PREFLIGHT_REF)):
            with self.assertRaises(ValueError):
                dev.validate_event(head, name, branch, repository, dict(event, ref=branch))

    def test_integration_request(self):
        repository, branch, head = "owner/project", "dev/preflight/task", "a" * 40
        row = {"state": "open", "number": 7,
               "base": {"ref": "main", "repo": {"full_name": repository}},
               "head": {"ref": branch, "sha": head, "repo": {"full_name": repository}}}
        self.assertIsNone(dev.integration_request([], repository, branch, head))
        self.assertEqual(dev.integration_request([row], repository, branch, head), 7)
        for key, value in (("ref", "dev/other"), ("sha", "b" * 40),
                           ("repo", {"full_name": "fork/project"})):
            bad = copy.deepcopy(row)
            bad["head"][key] = value
            with self.assertRaises(ValueError):
                dev.integration_request([bad], repository, branch, head)
        bad = copy.deepcopy(row)
        bad["base"]["ref"] = "other"
        for rows in ([bad], [row, row], [{}], None, {"items": []},
                     [dict(row, state="closed")], [dict(row, number=True)]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                dev.integration_request(rows, repository, branch, head)

    def test_host_configuration_and_targets(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            cache = build / "CMakeCache.txt"
            valid = "".join(f"{key}:BOOL={value}\n"
                            for key, value in dev.HOST_CONFIGURATION.items())
            cache.write_text(valid, encoding="utf-8")
            with patch.object(dev, "build_targets") as compile_targets, patch.object(dev, "tests") as test_targets:
                dev.host(build)
                compile_targets.assert_called_once_with(build, sorted(dev.HOST_TESTS.values()))
                test_targets.assert_called_once_with(build, dev.HOST_TESTS)
            self.assertIn("ue.host_checkpoint", dev.HOST_TESTS)
            self.assertIn("ue_host_checkpoint_tests", dev.HOST_TESTS.values())
            for content in (valid.replace("UE_BUILD_HOST:BOOL=ON", "UE_BUILD_HOST:BOOL=OFF"),
                            valid.replace("UE_BUILD_REMOTE_INTERACTION:BOOL=OFF",
                                          "UE_BUILD_REMOTE_INTERACTION:BOOL=ON"),
                            valid.replace("BUILD_TESTING:BOOL=ON\n", ""),
                            valid + "UE_BUILD_HOST:BOOL=ON\n"):
                cache.write_text(content, encoding="utf-8")
                with self.assertRaises(ValueError), patch.object(dev, "build_targets") as compile_targets:
                    dev.host(build)
                compile_targets.assert_not_called()

    def test_unknown_modes_and_empty(self):
        for row in (change("docs/new.md", new="120000"),
                    change("docs/new.md", new="000000", status="D"),
                    change("docs/new.md", new="100755")):
            self.assertEqual(dev.classify([row]), "broad")
        with self.assertRaises(ValueError):
            dev.classify([])

    def test_raw_inventory(self):
        header = b":100644 100644 1234567 7654321 M\0"
        self.assertEqual(dev.parse_changes(header + b"src/new.cpp\0"),
                         [change("src/new.cpp")])
        for raw in (b"", header, header + b"../escape\0",
                    header + b"bad\\path\0", header + b"a\0" + header + b"a\0"):
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                dev.parse_changes(raw)

    def test_allocation_shard(self):
        targets = ["ue_core.lib", "ue_a_benchmarks.exe", "ue_a_allocation_benchmarks.exe",
                   "ue_bounded_data_allocation_tests.exe", "ue_invocation_allocation_failure_tests.exe"]
        self.assertEqual(dev.allocation_targets({"all": targets}), sorted(targets[-2:]))
        with self.assertRaises(ValueError):
            dev.allocation_targets({"all": targets[:-1]})
        with patch.object(dev, "partition", return_value={
                "allocation": [targets[2], targets[4]], "native": [targets[0], targets[3]],
                "timing": [targets[1]]}):
            with self.assertRaisesRegex(ValueError, "Missing or ambiguous allocation-shard target"):
                dev.allocation_targets({"all": targets})

    def test_exact_ctest_selection(self):
        names = set(dev.ALLOCATION_TESTS)
        dev.verify_inventory(sorted(names), names)
        for actual in ([], [next(iter(names))], [*names, next(iter(names))],
                       [*names, "ue.unexpected"]):
            with self.assertRaises(ValueError):
                dev.verify_inventory(actual, names)


if __name__ == "__main__":
    unittest.main()
