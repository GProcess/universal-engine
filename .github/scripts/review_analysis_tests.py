import tempfile
import unittest
from pathlib import Path

from review_analysis import review_warnings


class ReviewTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        self.results = self.root / "results"
        self.results.mkdir()
        self.path = "test.cpp"
        self.blobs = {self.path: "a" * 40, "other.cpp": "b" * 40}
        self.entry = {"path": self.path, "line": 2, "column": 3,
                      "message": "Test message", "checker": "cplusplus.Move",
                      "sources": {self.path: 1}, "rationale": "Reviewed source"}
        self.manifest = {"compiler": "reference", "blobs": self.blobs.copy(),
                         "entries": [self.entry]}

    def review(self, lines, source=None, status=0, compiler="reference"):
        (self.results / "analyzer-0000.log").write_text("\n".join(lines), encoding="utf-8")
        record = {"source": source or self.path, "directory": str(self.root),
                  "warnings": len(lines), "returncode": status}
        return review_warnings([record], self.results, self.root,
                               self.manifest, compiler, self.blobs.get)

    def diagnostic(self, path=None, line=2, message="Test message", checker="cplusplus.Move"):
        return f"{self.root / (path or self.path)}:{line}:3: warning: {message} [{checker}]"

    def test_exact_review(self):
        result = self.review([self.diagnostic()])
        self.assertEqual(len(result["reviewed"]), 1)
        self.assertFalse(result["unexpected"])

    def test_unknown_message(self):
        self.assertTrue(self.review([self.diagnostic(message="Different")])["unexpected"])

    def test_new_leak(self):
        self.assertTrue(self.review([self.diagnostic(checker="cplusplus.NewDeleteLeaks")])["unexpected"])

    def test_different_location(self):
        self.assertTrue(self.review([self.diagnostic(line=4)])["unexpected"])

    def test_excess_occurrence(self):
        self.assertTrue(self.review([self.diagnostic(), self.diagnostic()])["unexpected"])

    def test_other_translation_unit(self):
        self.assertTrue(self.review([self.diagnostic()], source="other.cpp")["unexpected"])

    def test_changed_blob(self):
        self.blobs[self.path] = "c" * 40
        self.assertTrue(self.review([self.diagnostic()])["unexpected"])

    def test_compiler_change(self):
        self.assertTrue(self.review([self.diagnostic()], compiler="different")["unexpected"])

    def test_nonzero_exit(self):
        self.assertTrue(self.review([], status=1)["unexpected"])

    def test_unparsed_warning(self):
        self.assertTrue(self.review(["warning: unsupported option"])["unexpected"])

    def test_absence_reported(self):
        result = self.review([])
        self.assertEqual(len(result["absent"]), 1)
        self.assertFalse(result["unexpected"])


if __name__ == "__main__":
    unittest.main()
