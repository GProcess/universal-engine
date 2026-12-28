"""Positive and adversarial controls for the hosted benchmark partition."""
import json
from pathlib import Path
import tempfile
import unittest

import benchmark_shards as shards

REV = "a" * 40
PLAN = "b" * 64
TOOLCHAIN = "c" * 64


class BenchmarkShardTests(unittest.TestCase):
    def setUp(self):
        self.targets = ["ue_core.lib", "universal-engine.exe", "ue_native_loader_tests.exe",
                        "ue_invocation_allocation_failure_tests.exe", "ue_bounded_data_allocation_tests.exe",
                        "ue_a_allocation_benchmarks.exe",
                        "ue_a_benchmarks.exe", "ue_b_benchmarks-fixture.dll"]
        self.graph = "all:\n  input: phony\n" + "".join("    " + t + "\n" for t in self.targets) + "  outputs:\n"
        self.groups = shards.partition(self.targets)
        self.rows = [
            {"role": role, "revision": REV, "toolchain": TOOLCHAIN, "target_plan": PLAN,
             "targets": {r: len(self.groups[r]) for r in shards.ROLES},
             "built": len(self.groups[role]), "operation_plan": PLAN,
             "operations": {"native": 0, "allocation": 45, "timing": 44},
             "executed": {"native": 0, "allocation": 45, "timing": 44}[role]}
            for role in shards.ROLES
        ]

    def test_exact_default_graph_partition(self):
        self.assertEqual(shards.default_targets(self.graph), sorted(self.targets))
        self.assertEqual(shards.default_targets("ninja: Entering directory 'x'\n" + self.graph), sorted(self.targets))
        self.assertEqual(sorted(t for group in self.groups.values() for t in group), sorted(self.targets))
        self.assertEqual(len(self.groups["allocation"]), 3)
        self.assertIn("ue_bounded_data_allocation_tests.exe", self.groups["allocation"])
        self.assertEqual(len(self.groups["native"]), 3)
        self.assertEqual(shards.partition(list(reversed(self.targets))), self.groups)

    def test_outgoing_aliases_are_not_prerequisites(self):
        for suffix in ("    D:/a/project/build/all\n",
                       "    C:/Program Files/project/build/all\n    another-consumer\n"):
            self.assertEqual(shards.default_targets(self.graph + suffix), sorted(self.targets))

    def test_invalid_graphs(self):
        for graph in (self.graph.replace("input: phony", "input: CUSTOM_COMMAND"),
                      self.graph.replace("    ue_core.lib", "    | ue_core.lib"),
                      self.graph.replace("    ue_core.lib", "    ../ue_core.lib"),
                      self.graph.replace("    ue_core.lib", "    universal-engine.exe"),
                      self.graph + "unexpected\n"):
            with self.subTest(graph=graph), self.assertRaises(ValueError):
                shards.default_targets(graph)
        with self.assertRaises(ValueError):
            shards.partition(["ue_core.lib"])

    def test_nested_phony_aggregate_outputs(self):
        def graph(name, children):
            return name + ":\n  input: phony\n" + "".join(
                "    " + child + "\n" for child in children) + "  outputs:\n"
        graphs = {"all": graph("all", ["core.lib", "fixture/all"]),
                  "fixture/all": graph("fixture/all", ["fixture/child.exe", "fixture/deep/all"]),
                  "fixture/deep/all": graph("fixture/deep/all", ["fixture/deep/library.lib"])}
        plan = shards.target_plan(graphs.__getitem__)
        self.assertEqual(plan["all"], ["core.lib", "fixture/all"])
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            for name in ("core.lib", "fixture/child.exe", "fixture/deep/library.lib"):
                path = build / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            self.assertEqual(shards.verify_outputs(build, plan["all"], plan), 3)
            (build / "fixture/deep/library.lib").unlink()
            with self.assertRaisesRegex(ValueError, "Missing default build output"):
                shards.verify_outputs(build, plan["all"], plan)
        for wrong in (graph("fixture/deep/all", ["fixture/all"]),
                      graph("fixture/deep/all", []),
                      graph("fixture/deep/all", ["../escape"]),
                      graph("fixture/deep/all", ["fixture/deep/library.lib"]).replace("input: phony", "input: CUSTOM_COMMAND")):
            with self.subTest(wrong=wrong), self.assertRaises(ValueError):
                shards.target_plan({**graphs, "fixture/deep/all": wrong}.__getitem__)

    def test_execution_receipt(self):
        line = f"-- Benchmark execution receipt: role=allocation;plan={PLAN};allocation=45;timing=44;executed=45"
        self.assertEqual(shards.execution_receipt(line, "allocation")[2], 45)
        for wrong in (line.replace("executed=45", "executed=44"), line.replace("role=allocation", "role=timing"),
                      line.replace("allocation=45", "allocation=0"), line + "\n" + line, ""):
            with self.assertRaises(ValueError):
                shards.execution_receipt(wrong, "allocation")

    def test_complete_plan_receipts(self):
        result = shards.validate(self.rows, REV)
        self.assertEqual(sum(result["targets"].values()), len(self.targets))
        self.assertEqual(sum(result["operations"].values()), 89)

    def test_incomplete_or_inconsistent_receipts(self):
        for key, value in (("role", "allocation"), ("revision", "d" * 40), ("toolchain", "d" * 64),
                           ("target_plan", "d" * 64), ("operation_plan", "d" * 64), ("built", 99),
                           ("executed", 1), ("targets", {"native": 3, "allocation": 1, "timing": 2})):
            with self.subTest(key=key), self.assertRaises(ValueError):
                shards.validate([dict(self.rows[0], **{key: value}), *self.rows[1:]], REV)
        with self.assertRaises(ValueError):
            shards.validate(self.rows[:-1], REV)

    def test_provider_gate(self):
        jobs = [{"name": f"Qualification work / MSVC / benchmark-{role}", "id": i,
                 "status": "completed", "conclusion": "success",
                 "steps": [{"name": "Configure, build and qualify", "conclusion": "success"}]}
                for i, role in enumerate(shards.ROLES, 1)]
        def log(jid):
            return "2026-12-25T00:00:00.1Z " + shards.RECEIPT + json.dumps(self.rows[jid - 1])
        self.assertEqual(shards.collect(jobs, log, REV)["target_plan"], PLAN)
        for wrong in (jobs[:-1], [jobs[0], jobs[0], jobs[2]],
                      [dict(jobs[0], conclusion="skipped"), *jobs[1:]],
                      [dict(jobs[0], steps=[]), *jobs[1:]]):
            with self.assertRaises(ValueError):
                shards.collect(wrong, log, REV)
        for reader in (lambda jid: log(1), lambda jid: log(jid) + "\n" + log(jid)):
            with self.assertRaises(ValueError):
                shards.collect(jobs, reader, REV)


if __name__ == "__main__":
    unittest.main()
