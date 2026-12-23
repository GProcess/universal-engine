"""Regression tests for the conservative CI classification."""

import io
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import impact


class ImpactTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        old = os.getcwd()
        os.chdir(self.temp.name)
        self.addCleanup(os.chdir, old)
        self.git("init", "-q")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "user.name", "Test")
        self.write("README.md", "# Readme\n\n[Workflow](development/WORKFLOW.md)\n")
        self.write("development/WORKFLOW.md", "# Workflow\n")
        self.write("docs/universal-vision.md", "# Vision\n")
        self.write("docs/roadmap.md", "# Roadmap\n")
        self.write("docs/native-results.md", "# Contract\n")
        self.write("src/main.cpp", "int main() {}\n")
        self.base = self.commit()

    def git(self, *args):
        return subprocess.check_output(["git", *args]).decode().strip()

    def write(self, name, content):
        path = Path(name)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-qm", "test")
        return self.git("rev-parse", "HEAD")

    def expect(self, mode):
        self.assertEqual(impact.classify(self.base, self.commit())[0], mode)

    def test_governance(self):
        self.write("development/WORKFLOW.md", "# Updated workflow\n")
        self.expect("documentation")

    def test_vision(self):
        self.write("docs/universal-vision.md", "# Updated vision\n")
        self.expect("documentation")

    def test_roadmap(self):
        self.write("docs/roadmap.md", "# Updated roadmap\n")
        self.expect("documentation")

    def test_new_governance_doc(self):
        self.write("development/new.md", "# New\n")
        self.expect("documentation")

    def test_source(self):
        self.write("src/main.cpp", "int main() { return 1; }\n")
        self.expect("full")

    def test_mixed(self):
        self.write("development/WORKFLOW.md", "# Updated\n")
        self.write("src/main.cpp", "int main() { return 1; }\n")
        self.expect("full")

    def test_ci(self):
        self.write(".github/workflows/ci.yml", "name: CI\n")
        self.expect("full")

    def test_contract(self):
        self.write("docs/native-results.md", "# Updated contract\n")
        self.expect("full")

    def test_package_membership(self):
        self.write("docs/new.md", "# New doc\n")
        self.expect("full")

    def test_delete(self):
        Path("development/WORKFLOW.md").unlink()
        self.expect("full")

    def test_mode_change(self):
        os.chmod("development/WORKFLOW.md", 0o755)
        self.expect("full")

    def test_symlink(self):
        Path("development/WORKFLOW.md").unlink()
        Path("development/WORKFLOW.md").symlink_to("../src/main.cpp")
        self.expect("full")

    def test_code_example(self):
        fence = chr(96) * 3
        self.write("README.md", f"# Readme\n\n{fence}cpp\nint x;\n{fence}\n")
        self.expect("full")

    def test_mermaid(self):
        fence = chr(96) * 3
        self.write("docs/universal-vision.md",
                   f"# Vision\n\n{fence}mermaid\nflowchart TD\n A --> B\n{fence}\n")
        self.expect("documentation")

    def test_broken_link(self):
        self.write("README.md", "[Missing](missing.md)\n")
        with self.assertRaises(ValueError):
            impact.classify(self.base, self.commit())

    def test_open_fence(self):
        self.write("README.md", chr(96) * 3 + "cpp\nint x;\n")
        with self.assertRaises(ValueError):
            impact.classify(self.base, self.commit())

    def test_dispatch(self):
        self.assertIsNone(impact.revisions("workflow_dispatch", {}, self.base))

    def test_push(self):
        self.write("README.md", "# Updated\n")
        head = self.commit()
        self.assertEqual(impact.revisions("push", {
            "ref": "refs/heads/main", "before": self.base, "after": head,
            "forced": False}, head), self.base)

    def test_forced_push(self):
        self.assertIsNone(impact.revisions("push", {
            "ref": "refs/heads/main", "before": self.base, "after": self.base,
            "forced": True}, self.base))

    def test_pull_request(self):
        self.git("switch", "-qc", "feature")
        self.write("README.md", "# Feature\n")
        head = self.commit()
        self.git("switch", "-q", "--detach", self.base)
        self.git("merge", "--no-ff", "-qm", "merge", head)
        candidate = self.git("rev-parse", "HEAD")
        event = {"pull_request": {"base": {"sha": self.base, "ref": "main"},
                                  "head": {"sha": head}}}
        self.assertEqual(impact.revisions("pull_request", event, candidate), self.base)
        self.assertIsNone(impact.revisions("pull_request", event, head))

    def test_baseline(self):
        runs = [{"path": ".github/workflows/" + name, "head_sha": self.base,
                 "event": "push", "head_branch": "main", "run_number": 1,
                 "run_attempt": 1, "status": "completed", "conclusion": "success"}
                for name in impact.WORKFLOWS]
        with patch.dict(os.environ, {"GITHUB_REPOSITORY": "example/repo",
                                     "GITHUB_API_URL": "https://api.github.com",
                                     "GH_TOKEN": "test"}):
            with patch("urllib.request.urlopen", side_effect=OSError):
                self.assertFalse(impact.qualified_base(self.base))
            def check(rows):
                body = io.BytesIO(json.dumps({"total_count": len(rows),
                                              "workflow_runs": rows}).encode())
                with patch("urllib.request.urlopen", return_value=body):
                    return impact.qualified_base(self.base)
            self.assertTrue(check(runs))
            self.assertFalse(check(runs[:-1]))
            self.assertFalse(check(runs + [dict(runs[0], run_attempt=2,
                                                conclusion="failure")]))


if __name__ == "__main__":
    unittest.main()
