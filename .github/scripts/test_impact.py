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
        self.write("docs/distribution-compatibility.md", "# Distribution\n")
        self.write("docs/user-guide.md", "# User guide\n")
        self.write("docs/complete-only.md", "# Complete only\n")
        self.write("docs/abi-compatibility.md", "# ABI\n")
        self.guide = ("# SDK guide\n\n### Minimal CMake project\n\n"
                      "```cmake\nproject(Example)\n```\n\n"
                      "### Minimal program\n\n```cpp\nint main() {}\n```\n")
        self.write(impact.SDK_GUIDE, self.guide)
        self.write("LICENSE", "License\n")
        sdk = ("native-results.md", "sdk-integration.md", "abi-compatibility.md")
        self.write("cmake/Install.cmake", "set(ue_sdk_documents\n"
                   + "".join(f'    "{name}"\n' for name in sdk) + ")\n")
        self.write("cmake/Package.cmake",
                   'set(common_files\n    "${UE_DATA_INSTALL_DIR}/docs/distribution-compatibility.md"\n)\n'
                   'set(runtime_files\n    "${UE_DATA_INSTALL_DIR}/docs/user-guide.md"\n)\n'
                   "set(sdk_files\n"
                   + "".join('    "${UE_DATA_INSTALL_DIR}/docs/' + name + '"\n'
                             for name in sdk) + ")\n")
        self.write("tests/SdkTests.cmake", "# Reviewed snippet consumer\n")
        self.history = "docs/native-foundation-qualification.md"
        self.original = ("# Evidence\n\nMeasured 123 bytes.\n\n"
                         "| Metric | Value |\n| --- | --- |\n| Bytes | 123 |\n\n"
                         "See [contract](native-results.md).\n\n"
                         + chr(96) * 3 + "cpp\nint x = 1;\n" + chr(96) * 3 + "\n")
        self.write(self.history, self.original)
        self.write("src/main.cpp", "int main() {}\n")
        self.base = self.commit()
        guard = patch.object(impact, "SDK_TESTS_BLOB",
                             self.git("rev-parse", "HEAD:tests/SdkTests.cmake"))
        guard.start()
        self.addCleanup(guard.stop)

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
        self.expect("documentation")

    def test_technical_table_and_link(self):
        self.write("docs/abi-compatibility.md",
                   "# ABI\n\n| Contract | Reference |\n| --- | --- |\n"
                   "| Native | [Results](native-results.md) |\n")
        self.expect("documentation")

    def test_technical_changed_example(self):
        self.write("docs/native-results.md", "# Contract\n\n```cpp\nint x;\n```\n")
        self.base = self.commit()
        self.write("docs/native-results.md", "# Contract\n\n```cpp\nint y;\n```\n")
        self.expect("full")

    def test_technical_fence_delimiter_change(self):
        self.write("docs/native-results.md", "# Contract\n\n```cpp\nint x;\n```\n")
        self.base = self.commit()
        self.write("docs/native-results.md", "# Contract\n\n~~~~cpp\nint x;\n~~~~\n")
        self.expect("full")

    def test_technical_mermaid_only(self):
        self.write("docs/native-results.md",
                   "# Contract\n\n```mermaid\nflowchart TD\n A --> B\n```\n")
        self.expect("documentation")

    def test_technical_profile_link(self):
        self.write("docs/native-results.md", "# Contract\n\n[Complete](complete-only.md)\n")
        self.expect("full")

    def test_runtime_profile_link(self):
        self.write("docs/user-guide.md", "# User guide\n\n[SDK](sdk-integration.md)\n")
        self.expect("full")

    def test_complete_profile_link(self):
        self.write("docs/complete-only.md", "# Complete\n\n[SDK](sdk-integration.md)\n")
        self.expect("documentation")

    def test_technical_unknown_url_scheme(self):
        self.write("docs/native-results.md", "# Contract\n\n[Local](file:///tmp/test)\n")
        self.expect("full")

    def test_technical_duplicate_document(self):
        self.write("docs/native-results.md", "# ABI\n")
        self.expect("full")

    def test_technical_uncertain_membership(self):
        self.write("cmake/Install.cmake", "# Unreviewed inventory\n")
        self.base = self.commit()
        self.write("docs/native-results.md", "# Updated contract\n")
        self.expect("full")

    def test_sdk_guide_prose(self):
        self.write(impact.SDK_GUIDE, self.guide + "\n[ABI](abi-compatibility.md)\n")
        self.expect("documentation")

    def test_sdk_guide_changed_selector(self):
        self.write(impact.SDK_GUIDE, self.guide.replace("### Minimal program", "### Example"))
        self.expect("full")

    def test_sdk_guide_duplicate_selector(self):
        self.write(impact.SDK_GUIDE, self.guide + "\n### Minimal program\n")
        self.expect("full")

    def test_sdk_guide_selector_spacing(self):
        self.write(impact.SDK_GUIDE, self.guide.replace("### Minimal program\n\n", "### Minimal program\n"))
        self.expect("full")

    def test_sdk_guide_changed_consumer(self):
        self.write("tests/SdkTests.cmake", "# Unknown consumer\n")
        self.base = self.commit()
        self.write(impact.SDK_GUIDE, self.guide + "\nUpdated prose.\n")
        self.expect("full")

    def test_sdk_guide_changed_program(self):
        self.write(impact.SDK_GUIDE, self.guide.replace("int main() {}", "int main() { return 1; }"))
        self.expect("full")

    def annotate(self, source, prose="This record describes a past milestone."):
        heading, body = source.split("\n\n", 1)
        return (heading + "\n\n" + impact.HISTORICAL_MARKER + prose + "\n"
                + impact.HISTORICAL_FOOTER + body)

    def test_historical_context_annotation(self):
        self.write(self.history, self.annotate(self.original))
        self.expect("documentation")

    def test_update_historical_context(self):
        self.write(self.history, self.annotate(self.original))
        self.base = self.commit()
        self.write(self.history, self.annotate(
            self.original, "This record describes a past milestone.\n> It is not a current release guide."))
        self.expect("documentation")

    def test_remove_historical_context(self):
        self.write(self.history, self.annotate(self.original))
        self.base = self.commit()
        self.write(self.history, self.original)
        self.expect("full")

    def test_historical_original_must_remain_exact(self):
        for changed in (
            self.original.replace("123 bytes", "124 bytes"),
            self.original.replace("# Evidence", "# Updated evidence"),
            self.original.replace("| Bytes | 123 |", "| Bytes | 124 |"),
            self.original.replace("native-results.md", "roadmap.md"),
            self.original.replace("int x = 1;", "int x = 2;"),
        ):
            with self.subTest(changed=changed):
                self.write(self.history, self.annotate(changed))
                self.expect("full")

    def test_historical_context_is_plain_and_bounded(self):
        for prose in (
            "x" * 119,
            "A note.\n> " + "A line.\n> " * 5 + "Last line.",
            "A new [link](native-results.md).",
            "A new " + chr(96) + "example" + chr(96) + ".",
            "A new <script> example.",
        ):
            with self.subTest(prose=prose):
                self.write(self.history, self.annotate(self.original, prose))
                self.expect("full")
        self.write(self.history, self.annotate(self.original).replace(
            impact.HISTORICAL_FOOTER, "> A different footer.\n\n"))
        self.expect("full")

    def test_historical_annotation_does_not_extend_contract_scope(self):
        self.write("docs/native-results.md", self.annotate("# Contract\n\nAn API.\n"))
        self.expect("full")

    def test_new_historical_record_requires_full(self):
        self.write("docs/bootstrap-qualification.md", self.annotate(self.original))
        self.expect("full")

    def test_duplicate_historical_document_requires_full(self):
        original = "# Evidence\n\nAn old record.\n"
        self.write(self.history, original)
        self.base = self.commit()
        annotated = self.annotate(original)
        self.write(self.history, annotated)
        self.write("docs/roadmap.md", annotated)
        candidate = self.commit()
        self.assertFalse(impact.distinct_document_blobs(candidate))
        self.assertEqual(impact.classify(self.base, candidate),
                         ("full", "Ambiguous installed documentation inventory"))

    def test_historical_fixed_link_requires_roadmap(self):
        Path("docs/roadmap.md").unlink()
        self.base = self.commit()
        self.write(self.history, self.annotate(self.original))
        with self.assertRaises(ValueError):
            impact.classify(self.base, self.commit())

    def test_mixed_historical_and_source_requires_full(self):
        self.write(self.history, self.annotate(self.original))
        self.write("src/main.cpp", "int main() { return 1; }\n")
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
