"""Positive and negative controls for the development-only preflight."""
import unittest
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
