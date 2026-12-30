"""Negative controls for exact-tree integration proof transfer."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import reuse_qualification as reuse

BASE, HEAD, MAIN, MERGE, TREE = (c * 40 for c in "abcde")
REPO = "example/repo"
PREFIX = "/repos/" + REPO
TIME = "2026-12-23T12:00:00Z"


class ProviderFixture:
    def __init__(self):
        repository = {"id": 7, "full_name": REPO}
        self.pr = {"number": 17, "merged": True, "merge_commit_sha": MAIN,
                   "merged_at": TIME,
                   "base": {"sha": BASE, "ref": "main", "repo": repository},
                   "head": {"sha": HEAD, "ref": "feature", "repo": repository}}
        self.commits = {
            HEAD: {"sha": HEAD, "tree": {"sha": TREE}, "parents": [{"sha": BASE}]},
            MERGE: {"sha": MERGE, "tree": {"sha": TREE},
                    "parents": [{"sha": BASE}, {"sha": HEAD}]},
        }
        self.runs, self.jobs, self.artifacts, self.logs = [], {}, {}, {}
        next_artifact = 200
        for i, (workflow, names) in enumerate(reuse.EXPECTED.items(), 1):
            self.runs.append({"id": i, "path": ".github/workflows/" + workflow,
                              "head_sha": HEAD, "head_branch": "feature",
                              "head_repository": repository, "repository": repository,
                              "event": "pull_request", "run_number": i, "run_attempt": 1,
                              "status": "completed", "conclusion": "success"})
            self.jobs[i] = []
            for j, name in enumerate(sorted(names), 1):
                job_id = i * 100 + j
                steps = [{"name": n, "status": "completed", "conclusion": "success"}
                         for n in ("Test impact policy", "Classify exact candidate")]
                self.jobs[i].append({"id": job_id, "name": name, "status": "completed",
                                     "conclusion": "success", "completed_at": TIME, "steps": steps})
                if name == reuse.IMPACT:
                    self.logs[job_id] = (f"{TIME} Impact: full; Full qualification; "
                                         f"base={BASE}; candidate={MERGE}\n")
            self.artifacts[i] = []
            for name in sorted(reuse.expected_artifacts(workflow, 1)):
                next_artifact += 1
                self.artifacts[i].append({"id": next_artifact, "name": name, "expired": False,
                                          "digest": "sha256:" + "f" * 64, "size_in_bytes": 100})

    @staticmethod
    def listing(rows, key):
        return {"total_count": len(rows), key: rows}

    def data(self, path):
        p = path.removeprefix(PREFIX)
        if p == f"/commits/{MAIN}/pulls?per_page=100":
            return [{"number": 17}]
        if p == "/pulls/17":
            return self.pr
        if p.startswith("/git/commits/"):
            return self.commits[p.split("/")[-1]]
        if p.startswith("/actions/runs?"):
            return self.listing(self.runs, "workflow_runs")
        parts = p.split("/")
        if parts[2] == "runs":
            run_id = int(parts[3])
            if "/jobs?" in p:
                return self.listing(self.jobs[run_id], "jobs")
            if "/artifacts?" in p:
                return self.listing(self.artifacts[run_id], "artifacts")
        raise AssertionError(path)

    def log(self, path):
        return self.logs[int(path.split("/")[-2])]


class ProviderTests(unittest.TestCase):
    def setUp(self):
        self.f = ProviderFixture()

    def verify(self):
        return reuse.verify(REPO, BASE, MAIN, TREE, self.f.data, self.f.log)

    def reject(self):
        with self.assertRaises((ValueError, KeyError, TypeError)):
            self.verify()

    def test_exact_full_equivalence(self):
        p = self.verify()
        self.assertEqual(p["tested"], MERGE)
        self.assertEqual(p["integrated"], MAIN)
        self.assertEqual(sum(r["jobs"] for r in p["runs"]), 58)
        self.assertEqual(sum(len(r["artifacts"]) for r in p["runs"]), 7)

    def test_wrong_tree(self):
        self.f.commits[MERGE]["tree"]["sha"] = HEAD
        self.reject()

    def test_wrong_head_tree(self):
        self.f.commits[HEAD]["tree"]["sha"] = BASE
        self.reject()

    def test_wrong_parents(self):
        self.f.commits[MERGE]["parents"].reverse()
        self.reject()

    def test_wrong_base(self):
        self.f.pr["base"]["sha"] = HEAD
        self.reject()

    def test_not_merged(self):
        self.f.pr["merged"] = False
        self.reject()

    def test_wrong_pr_target(self):
        self.f.pr["merge_commit_sha"] = HEAD
        self.reject()

    def test_foreign_head(self):
        self.f.pr["head"]["repo"] = {"id": 8, "full_name": "other/repo"}
        self.reject()

    def test_missing_workflow(self):
        self.f.runs.pop()
        self.reject()

    def test_latest_failed_attempt(self):
        self.f.runs.append(dict(self.f.runs[0], run_attempt=2, conclusion="failure"))
        self.reject()

    def test_wrong_event(self):
        self.f.runs[0]["event"] = "push"
        self.reject()

    def test_skipped_job(self):
        self.f.jobs[1][0]["conclusion"] = "skipped"
        self.reject()

    def test_failed_step(self):
        self.f.jobs[1][0]["steps"][0]["conclusion"] = "failure"
        self.reject()

    def test_missing_job(self):
        self.f.jobs[1].pop()
        self.reject()

    def test_post_merge_job(self):
        self.f.jobs[1][0]["completed_at"] = "2026-12-23T12:01:00Z"
        self.reject()

    def test_lightweight_pr_not_full(self):
        job = next(iter(self.f.logs))
        self.f.logs[job] = self.f.logs[job].replace("Impact: full", "Impact: documentation")
        self.reject()

    def test_inconsistent_merge(self):
        job = next(iter(self.f.logs))
        self.f.logs[job] = self.f.logs[job].replace(MERGE, HEAD)
        self.reject()

    def test_duplicate_receipt(self):
        job = next(iter(self.f.logs))
        self.f.logs[job] *= 2
        self.reject()

    def test_missing_applications(self):
        rows = next(rows for rows in self.f.artifacts.values()
                    if any(item["name"] == "universal-engine-applications-MSVC-1" for item in rows))
        rows.pop()
        self.reject()

    def test_expired_artifact(self):
        next(x for x in self.f.artifacts.values() if x)[0]["expired"] = True
        self.reject()

    def test_missing_digest(self):
        next(x for x in self.f.artifacts.values() if x)[0]["digest"] = None
        self.reject()

    def test_missing_artifact(self):
        next(x for x in self.f.artifacts.values() if x).pop()
        self.reject()

    def test_duplicate_artifact_id(self):
        rows = next(x for x in self.f.artifacts.values() if len(x) > 1)
        rows[1]["id"] = rows[0]["id"]
        self.reject()

    def test_truncated_jobs(self):
        def truncated(path):
            result = self.f.data(path)
            if "/jobs?" in path:
                return dict(result, total_count=result["total_count"] + 1)
            return result
        with self.assertRaises(ValueError):
            reuse.verify(REPO, BASE, MAIN, TREE, truncated, self.f.log)

    def test_ambiguous_pr(self):
        def ambiguous(path):
            if "/pulls?" in path:
                return [{"number": 17}, {"number": 18}]
            return self.f.data(path)
        with self.assertRaises(ValueError):
            reuse.verify(REPO, BASE, MAIN, TREE, ambiguous, self.f.log)

    def test_api_unavailable(self):
        with patch.object(reuse, "eligible_changes", return_value=True), \
                patch.object(reuse, "git", return_value=TREE.encode()), \
                patch.object(reuse, "verify", side_effect=OSError), \
                patch.dict(os.environ, {"GITHUB_REPOSITORY": REPO}):
            self.assertIsNone(reuse.try_reuse(BASE, MAIN)[0])


class ChangeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        old = os.getcwd()
        os.chdir(temp.name)
        self.addCleanup(os.chdir, old)
        self.git("init", "-q")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "user.name", "Test")
        self.write("CMakeLists.txt", "project(Test\n    VERSION 0.5.0\n)\n")
        self.write("src/main.cpp", "int main() { return 0; }\n")
        self.write("cmake/Distribution.cmake", "# metadata\n")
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

    def expect(self, expected):
        self.assertEqual(reuse.eligible_changes(self.base, self.commit()), expected)

    def test_source(self):
        self.write("src/main.cpp", "int main() { return 1; }\n")
        self.expect(True)

    def test_add_header(self):
        self.write("include/ue/Example.hpp", "#pragma once\n")
        self.expect(True)

    def test_build_target(self):
        self.write("CMakeLists.txt", "project(Test\n    VERSION 0.5.0\n)\nadd_library(test STATIC src/main.cpp)\n")
        self.expect(True)

    def test_version_change(self):
        self.write("CMakeLists.txt", "project(Test\n    VERSION 0.6.0\n)\n")
        self.expect(False)

    def test_prerelease_transitions(self):
        numeric = "project(Test\n    VERSION 1.0.0\n)\n"
        self.write("CMakeLists.txt", numeric + 'set(UE_RELEASE_SUFFIX "rc.1")\n')
        self.base = self.commit()
        self.write("CMakeLists.txt", numeric + 'set(UE_RELEASE_SUFFIX "rc.2")\n')
        self.expect(False)
        self.base = self.git("rev-parse", "HEAD")
        self.write("CMakeLists.txt", numeric + 'set(UE_RELEASE_SUFFIX "")\n')
        self.expect(False)

    def test_unchanged_prerelease(self):
        self.write("CMakeLists.txt", 'project(Test\n    VERSION 1.0.0\n)\nset(UE_RELEASE_SUFFIX "rc.1")\n')
        self.base = self.commit()
        self.write("src/main.cpp", "int main() { return 1; }\n")
        self.expect(True)

    def test_policy_change(self):
        self.write(".github/workflows/ci.yml", "name: CI\n")
        self.expect(False)

    def test_dependency_manifest(self):
        self.write("examples/vcpkg.json", "{}\n")
        self.expect(False)

    def test_provenance_generation_change(self):
        self.write("cmake/Distribution.cmake", "# changed metadata\n")
        self.expect(False)

    def test_revision_sensitive_code(self):
        self.write("src/main.cpp", 'const char* revision = "test";\n')
        self.expect(False)

    def test_environment_input(self):
        self.write("src/main.cpp", 'auto x = getenv("EXAMPLE");\n')
        self.expect(False)

    def test_deletion(self):
        Path("src/main.cpp").unlink()
        self.expect(False)

    def test_mode_change(self):
        os.chmod("src/main.cpp", 0o755)
        self.expect(False)

    def test_multiple_commits(self):
        self.write("src/main.cpp", "int main() { return 1; }\n")
        self.commit()
        self.write("src/main.cpp", "int main() { return 2; }\n")
        self.expect(False)


if __name__ == "__main__":
    unittest.main()
