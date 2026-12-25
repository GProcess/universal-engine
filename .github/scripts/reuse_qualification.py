"""Conservative transfer of full PR qualification to an identical integrated tree.

Only reuse source-tree evidence from a successful full, same-repository PR
merged to main. A new revision is not a new binary or distribution proof.
Missing/ambiguous provider evidence selects full qualification.
"""
import datetime
import json
import os
import re
import subprocess
import urllib.parse
import urllib.request

from provider_receipt import EXPECTED, IMPACT

SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"sha256:[0-9a-f]{64}\Z")
VERSION = re.compile(r"(?m)^\s+VERSION (\d+\.\d+\.\d+)\s*$")
RELEASE_SUFFIX = re.compile(r'(?m)^set\(UE_RELEASE_SUFFIX[^\n]*
# The approved project derives source_revision only for build-info.txt.
# New or modified history/environment/clock-dependent inputs need full review.
SENSITIVE = re.compile(
    r"\b(?:git|GIT_[A-Z_]+|GITHUB_[A-Z_]+|commit|revision|source_revision|"
    r"source_state|build-info|SOURCE_DATE_EPOCH|__DATE__|__TIME__|__TIMESTAMP__|"
    r"getenv|GetEnvironmentVariable\w*|ENVIRONMENT|ENV)\b|\.git(?:/|\b)",
    re.IGNORECASE,
)
SOURCE_ROOTS = ("app/", "src/", "include/", "tests/", "benchmarks/",
                "examples/", "probes/", "cmake/")
DOC_ROOTS = ("docs/", "development/")
SOURCE_FILES = {"CMakeLists.txt", "CMakePresets.json"}
DOC_FILES = {"README.md", "AGENTS.md"}
MAX_JSON = 4 * 1024 * 1024
MAX_LOG = 2 * 1024 * 1024


def git(*args):
    return subprocess.check_output(["git", *args], stderr=subprocess.PIPE)


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def eligible_changes(base, candidate):
    """Use a narrow input policy; source proof is not a general equivalence proof."""
    require(SHA.fullmatch(base) and SHA.fullmatch(candidate), "Invalid revision")
    if git("rev-list", "--parents", "-n", "1", candidate).decode().split() != [candidate, base]:
        return False
    cmake_inputs = [git("show", rev + ":CMakeLists.txt").decode("utf-8")
                    for rev in (base, candidate)]
    versions = [VERSION.findall(value) for value in cmake_inputs]
    suffixes = [RELEASE_SUFFIX.findall(value) for value in cmake_inputs]
    for value, declarations in zip(cmake_inputs, suffixes):
        if not declarations and "UE_RELEASE_SUFFIX" not in value:
            continue
        if len(declarations) != 1 or not re.fullmatch(
                r'set\(UE_RELEASE_SUFFIX "((?:rc\.[1-9][0-9]*)?)"\)', declarations[0]):
            return False
    if len(versions[0]) != 1 or versions[0] != versions[1] or suffixes[0] != suffixes[1]:
        return False  # Release/version transitions produce exact-main artifacts.
    fields = git("diff", "--raw", "--no-renames", "-z", base, candidate, "--").split(b"\0")[:-1]
    if not fields or len(fields) % 2:
        return False
    for header, raw_name in zip(fields[::2], fields[1::2]):
        old, new, _, _, status = header.decode("ascii").lstrip(":").split()
        name = raw_name.decode("utf-8")
        if status not in {"A", "M"} or old not in {"000000", "100644"} or new != "100644":
            return False
        if name in DOC_FILES or (name.startswith(DOC_ROOTS) and name.endswith(".md")):
            continue
        if name not in SOURCE_FILES and not name.startswith(SOURCE_ROOTS):
            return False
        if name == "cmake/Distribution.cmake":
            return False  # Reviewed revision-dependent generation boundary.
        # Reject changes to dependency manifests, submodule/configuration files,
        # scripts and unknown inputs even inside otherwise known directories.
        if name not in SOURCE_FILES and not name.endswith(
                (".cpp", ".hpp", ".c", ".h", ".cmake", "CMakeLists.txt")):
            return False
        patch = git("diff", "--no-ext-diff", "--no-textconv", "--unified=0",
                    base, candidate, "--", ":(literal)" + name).decode("utf-8")
        if any(SENSITIVE.search(line[1:]) for line in patch.splitlines()
               if line.startswith(("+", "-")) and not line.startswith(("+++ ", "--- "))):
            return False
    return True


def request(path, maximum):
    # Fixed trusted API origin; never forward token to redirected log storage.
    req = urllib.request.Request("https://api.github.com" + path, headers={
        "Accept": "application/vnd.github+json",
        "User-Agent": "UE-integration-equivalence",
        "X-GitHub-Api-Version": "2022-11-28",
    })
    req.add_unredirected_header("Authorization", "Bearer " + os.environ["GH_TOKEN"])
    with urllib.request.urlopen(req, timeout=12) as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https",
                "Non-HTTPS provider response")
        raw = response.read(maximum + 1)
    require(len(raw) <= maximum, "Oversized provider response")
    return raw


def data(path):
    return json.loads(request(path, MAX_JSON))


def logs(path):
    return request(path, MAX_LOG).decode("utf-8")


def complete(payload, key):
    rows = payload[key]
    require(payload["total_count"] == len(rows), "Truncated provider inventory")
    return rows


def instant(value):
    parsed = datetime.datetime.fromisoformat(value.replace("Z", "+00:00"))
    require(parsed.tzinfo is not None, "Missing provider timezone")
    return parsed


def commit_tree(record, sha, parents=None):
    require(record["sha"] == sha and SHA.fullmatch(record["tree"]["sha"]),
            "Unexpected Git object")
    if parents is not None:
        require([p["sha"] for p in record["parents"]] == parents,
                "Unexpected test merge parents")
    return record["tree"]["sha"]


def expected_artifacts(workflow, attempt):
    if workflow == "distribution.yml":
        return {f"universal-engine-{platform}-{compiler}-{attempt}"
                for platform, compiler in (("Windows", "MSVC"), ("Linux", "GCC"), ("Linux", "Clang"))}
    if workflow == "qualification.yml":
        return {f"universal-engine-library-only-{compiler}-{attempt}" for compiler in ("GCC", "MSVC")}
    return set()


def verify(repo, base, candidate, tree, read=data, read_logs=logs):
    """Verify provider records for one exact, already integrated source tree."""
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo), "Invalid repository")
    require(all(SHA.fullmatch(x) for x in (base, candidate, tree)), "Invalid Git identity")
    prefix = f"/repos/{repo}"
    associated = read(f"{prefix}/commits/{candidate}/pulls?per_page=100")
    require(isinstance(associated, list) and len(associated) == 1, "Ambiguous associated PR")
    number = associated[0]["number"]
    require(type(number) is int and number > 0, "Invalid PR identity")
    pr = read(f"{prefix}/pulls/{number}")
    require(pr["number"] == number and pr["merged"] is True and pr["merge_commit_sha"] == candidate,
            "No exact merged PR")
    head = pr["head"]["sha"]
    repo_id = pr["base"]["repo"]["id"]
    require(SHA.fullmatch(head) and pr["base"]["ref"] == "main" and pr["base"]["sha"] == base
            and pr["base"]["repo"]["full_name"] == repo
            and pr["head"]["repo"]["id"] == repo_id and pr["head"]["repo"]["full_name"] == repo,
            "Unexpected PR source/base/repository")
    merged = instant(pr["merged_at"])
    require(commit_tree(read(f"{prefix}/git/commits/{head}"), head) == tree,
            "Original head tree differs")
    query = urllib.parse.urlencode({"head_sha": head, "event": "pull_request", "per_page": 100})
    runs = complete(read(f"{prefix}/actions/runs?{query}"), "workflow_runs")
    latest = {}
    for run in runs:
        workflow = run["path"].removeprefix(".github/workflows/")
        if workflow not in EXPECTED:
            continue
        require(run["head_sha"] == head and run["event"] == "pull_request"
                and run["head_branch"] == pr["head"]["ref"]
                and run["head_repository"]["id"] == repo_id
                and run["repository"]["id"] == repo_id, "Unexpected PR workflow source")
        order = (run["run_number"], run["run_attempt"])
        if workflow not in latest or order > latest[workflow][0]:
            latest[workflow] = (order, run)
    require(set(latest) == set(EXPECTED), "Missing full PR workflows")
    ids, artifact_ids, merge_sha, reports = set(), set(), None, []
    for workflow in sorted(latest):
        run = latest[workflow][1]
        run_id, attempt = run["id"], run["run_attempt"]
        require(type(run_id) is int and run_id > 0 and run_id not in ids
                and type(attempt) is int and attempt > 0
                and run["status"] == "completed" and run["conclusion"] == "success",
                "Non-successful or duplicate PR run")
        ids.add(run_id)
        jobs = complete(read(f"{prefix}/actions/runs/{run_id}/attempts/{attempt}/jobs?per_page=100"),
                        "jobs")
        require(len(jobs) == len(EXPECTED[workflow])
                and {j["name"] for j in jobs} == EXPECTED[workflow], "Unexpected full job inventory")
        require(all(j["status"] == "completed" and j["conclusion"] == "success"
                    and instant(j["completed_at"]) <= merged and j["steps"]
                    and all(s["status"] == "completed" and s["conclusion"] in ("success", "skipped")
                            for s in j["steps"]) for j in jobs),
                "Incomplete, skipped, failed or post-merge PR job")
        impact = next(j for j in jobs if j["name"] == IMPACT)
        require({"Test impact policy", "Classify exact candidate"} <=
                {s["name"] for s in impact["steps"] if s["conclusion"] == "success"},
                "Missing successful impact checks")
        # A provider-owned log records the actual checkout GITHUB_SHA, not
        # merely the PR head exposed by the workflow run API. Require the
        # same full classification and exact base/test-merge across all five.
        log = read_logs(f"{prefix}/actions/jobs/{impact['id']}/logs")
        rows = [line for line in log.splitlines() if re.search(r"\bImpact: ", line)]
        require(len(rows) == 1, "Missing or ambiguous impact receipt")
        match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z Impact: full; [^;\r\n]+; "
                             r"base=([0-9a-f]{40}); candidate=([0-9a-f]{40})", rows[0])
        require(match is not None and match[1] == base, "Not an exact full PR qualification")
        if merge_sha is None:
            merge_sha = match[2]
            require(commit_tree(read(f"{prefix}/git/commits/{merge_sha}"), merge_sha,
                                [base, head]) == tree, "Test merge tree differs")
        require(match[2] == merge_sha, "Different tested merge revisions")
        expected = expected_artifacts(workflow, attempt)
        assets = []
        if expected:
            artifacts = complete(read(f"{prefix}/actions/runs/{run_id}/artifacts?per_page=100"),
                                 "artifacts")
            selected = [a for a in artifacts if a["name"] in expected]
            require(len(selected) == len(expected) and {a["name"] for a in selected} == expected,
                    "Missing original full artifacts")
            for artifact in sorted(selected, key=lambda a: a["name"]):
                aid = artifact["id"]
                require(type(aid) is int and aid > 0 and aid not in artifact_ids
                        and artifact["expired"] is False
                        and DIGEST.fullmatch(artifact.get("digest") or "")
                        and type(artifact["size_in_bytes"]) is int and artifact["size_in_bytes"] > 0,
                        "Expired, duplicate or unverified artifact")
                artifact_ids.add(aid)
                assets.append({"id": aid, "name": artifact["name"], "digest": artifact["digest"]})
        reports.append({"workflow": workflow, "run": run_id, "attempt": attempt,
                        "impact_job": impact["id"], "jobs": len(jobs), "artifacts": assets})
    require(len(artifact_ids) == 5, "Incomplete original archive provenance")
    return {"schema": 1, "pr": number, "base": base, "head": head, "tested": merge_sha,
            "integrated": candidate, "tree": tree, "runs": reports}


def try_reuse(base, candidate):
    try:
        if not eligible_changes(base, candidate):
            return None, "Revision-sensitive, release, policy or unknown change"
        tree = git("rev-parse", candidate + "^{tree}").decode().strip()
        proof = verify(os.environ["GITHUB_REPOSITORY"], base, candidate, tree)
        return proof, "Exact previously qualified PR tree"
    except (OSError, ValueError, KeyError, TypeError, AttributeError, IndexError,
            subprocess.SubprocessError) as error:
        # Keep error text out of the log; remote responses may contain data.
        return None, f"Equivalence unavailable ({type(error).__name__})"
)
# The approved project derives source_revision only for build-info.txt.
# New or modified history/environment/clock-dependent inputs need full review.
SENSITIVE = re.compile(
    r"\b(?:git|GIT_[A-Z_]+|GITHUB_[A-Z_]+|commit|revision|source_revision|"
    r"source_state|build-info|SOURCE_DATE_EPOCH|__DATE__|__TIME__|__TIMESTAMP__|"
    r"getenv|GetEnvironmentVariable\w*|ENVIRONMENT|ENV)\b|\.git(?:/|\b)",
    re.IGNORECASE,
)
SOURCE_ROOTS = ("app/", "src/", "include/", "tests/", "benchmarks/",
                "examples/", "probes/", "cmake/")
DOC_ROOTS = ("docs/", "development/")
SOURCE_FILES = {"CMakeLists.txt", "CMakePresets.json"}
DOC_FILES = {"README.md", "AGENTS.md"}
MAX_JSON = 4 * 1024 * 1024
MAX_LOG = 2 * 1024 * 1024


def git(*args):
    return subprocess.check_output(["git", *args], stderr=subprocess.PIPE)


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def eligible_changes(base, candidate):
    """Use a narrow input policy; source proof is not a general equivalence proof."""
    require(SHA.fullmatch(base) and SHA.fullmatch(candidate), "Invalid revision")
    if git("rev-list", "--parents", "-n", "1", candidate).decode().split() != [candidate, base]:
        return False
    versions = [VERSION.findall(git("show", rev + ":CMakeLists.txt").decode("utf-8"))
                for rev in (base, candidate)]
    if len(versions[0]) != 1 or versions[0] != versions[1]:
        return False  # Release/version transitions produce exact-main artifacts.
    fields = git("diff", "--raw", "--no-renames", "-z", base, candidate, "--").split(b"\0")[:-1]
    if not fields or len(fields) % 2:
        return False
    for header, raw_name in zip(fields[::2], fields[1::2]):
        old, new, _, _, status = header.decode("ascii").lstrip(":").split()
        name = raw_name.decode("utf-8")
        if status not in {"A", "M"} or old not in {"000000", "100644"} or new != "100644":
            return False
        if name in DOC_FILES or (name.startswith(DOC_ROOTS) and name.endswith(".md")):
            continue
        if name not in SOURCE_FILES and not name.startswith(SOURCE_ROOTS):
            return False
        if name == "cmake/Distribution.cmake":
            return False  # Reviewed revision-dependent generation boundary.
        # Reject changes to dependency manifests, submodule/configuration files,
        # scripts and unknown inputs even inside otherwise known directories.
        if name not in SOURCE_FILES and not name.endswith(
                (".cpp", ".hpp", ".c", ".h", ".cmake", "CMakeLists.txt")):
            return False
        patch = git("diff", "--no-ext-diff", "--no-textconv", "--unified=0",
                    base, candidate, "--", ":(literal)" + name).decode("utf-8")
        if any(SENSITIVE.search(line[1:]) for line in patch.splitlines()
               if line.startswith(("+", "-")) and not line.startswith(("+++ ", "--- "))):
            return False
    return True


def request(path, maximum):
    # Fixed trusted API origin; never forward token to redirected log storage.
    req = urllib.request.Request("https://api.github.com" + path, headers={
        "Accept": "application/vnd.github+json",
        "User-Agent": "UE-integration-equivalence",
        "X-GitHub-Api-Version": "2022-11-28",
    })
    req.add_unredirected_header("Authorization", "Bearer " + os.environ["GH_TOKEN"])
    with urllib.request.urlopen(req, timeout=12) as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https",
                "Non-HTTPS provider response")
        raw = response.read(maximum + 1)
    require(len(raw) <= maximum, "Oversized provider response")
    return raw


def data(path):
    return json.loads(request(path, MAX_JSON))


def logs(path):
    return request(path, MAX_LOG).decode("utf-8")


def complete(payload, key):
    rows = payload[key]
    require(payload["total_count"] == len(rows), "Truncated provider inventory")
    return rows


def instant(value):
    parsed = datetime.datetime.fromisoformat(value.replace("Z", "+00:00"))
    require(parsed.tzinfo is not None, "Missing provider timezone")
    return parsed


def commit_tree(record, sha, parents=None):
    require(record["sha"] == sha and SHA.fullmatch(record["tree"]["sha"]),
            "Unexpected Git object")
    if parents is not None:
        require([p["sha"] for p in record["parents"]] == parents,
                "Unexpected test merge parents")
    return record["tree"]["sha"]


def expected_artifacts(workflow, attempt):
    if workflow == "distribution.yml":
        return {f"universal-engine-{platform}-{compiler}-{attempt}"
                for platform, compiler in (("Windows", "MSVC"), ("Linux", "GCC"), ("Linux", "Clang"))}
    if workflow == "qualification.yml":
        return {f"universal-engine-library-only-{compiler}-{attempt}" for compiler in ("GCC", "MSVC")}
    return set()


def verify(repo, base, candidate, tree, read=data, read_logs=logs):
    """Verify provider records for one exact, already integrated source tree."""
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo), "Invalid repository")
    require(all(SHA.fullmatch(x) for x in (base, candidate, tree)), "Invalid Git identity")
    prefix = f"/repos/{repo}"
    associated = read(f"{prefix}/commits/{candidate}/pulls?per_page=100")
    require(isinstance(associated, list) and len(associated) == 1, "Ambiguous associated PR")
    number = associated[0]["number"]
    require(type(number) is int and number > 0, "Invalid PR identity")
    pr = read(f"{prefix}/pulls/{number}")
    require(pr["number"] == number and pr["merged"] is True and pr["merge_commit_sha"] == candidate,
            "No exact merged PR")
    head = pr["head"]["sha"]
    repo_id = pr["base"]["repo"]["id"]
    require(SHA.fullmatch(head) and pr["base"]["ref"] == "main" and pr["base"]["sha"] == base
            and pr["base"]["repo"]["full_name"] == repo
            and pr["head"]["repo"]["id"] == repo_id and pr["head"]["repo"]["full_name"] == repo,
            "Unexpected PR source/base/repository")
    merged = instant(pr["merged_at"])
    require(commit_tree(read(f"{prefix}/git/commits/{head}"), head) == tree,
            "Original head tree differs")
    query = urllib.parse.urlencode({"head_sha": head, "event": "pull_request", "per_page": 100})
    runs = complete(read(f"{prefix}/actions/runs?{query}"), "workflow_runs")
    latest = {}
    for run in runs:
        workflow = run["path"].removeprefix(".github/workflows/")
        if workflow not in EXPECTED:
            continue
        require(run["head_sha"] == head and run["event"] == "pull_request"
                and run["head_branch"] == pr["head"]["ref"]
                and run["head_repository"]["id"] == repo_id
                and run["repository"]["id"] == repo_id, "Unexpected PR workflow source")
        order = (run["run_number"], run["run_attempt"])
        if workflow not in latest or order > latest[workflow][0]:
            latest[workflow] = (order, run)
    require(set(latest) == set(EXPECTED), "Missing full PR workflows")
    ids, artifact_ids, merge_sha, reports = set(), set(), None, []
    for workflow in sorted(latest):
        run = latest[workflow][1]
        run_id, attempt = run["id"], run["run_attempt"]
        require(type(run_id) is int and run_id > 0 and run_id not in ids
                and type(attempt) is int and attempt > 0
                and run["status"] == "completed" and run["conclusion"] == "success",
                "Non-successful or duplicate PR run")
        ids.add(run_id)
        jobs = complete(read(f"{prefix}/actions/runs/{run_id}/attempts/{attempt}/jobs?per_page=100"),
                        "jobs")
        require(len(jobs) == len(EXPECTED[workflow])
                and {j["name"] for j in jobs} == EXPECTED[workflow], "Unexpected full job inventory")
        require(all(j["status"] == "completed" and j["conclusion"] == "success"
                    and instant(j["completed_at"]) <= merged and j["steps"]
                    and all(s["status"] == "completed" and s["conclusion"] in ("success", "skipped")
                            for s in j["steps"]) for j in jobs),
                "Incomplete, skipped, failed or post-merge PR job")
        impact = next(j for j in jobs if j["name"] == IMPACT)
        require({"Test impact policy", "Classify exact candidate"} <=
                {s["name"] for s in impact["steps"] if s["conclusion"] == "success"},
                "Missing successful impact checks")
        # A provider-owned log records the actual checkout GITHUB_SHA, not
        # merely the PR head exposed by the workflow run API. Require the
        # same full classification and exact base/test-merge across all five.
        log = read_logs(f"{prefix}/actions/jobs/{impact['id']}/logs")
        rows = [line for line in log.splitlines() if re.search(r"\bImpact: ", line)]
        require(len(rows) == 1, "Missing or ambiguous impact receipt")
        match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z Impact: full; [^;\r\n]+; "
                             r"base=([0-9a-f]{40}); candidate=([0-9a-f]{40})", rows[0])
        require(match is not None and match[1] == base, "Not an exact full PR qualification")
        if merge_sha is None:
            merge_sha = match[2]
            require(commit_tree(read(f"{prefix}/git/commits/{merge_sha}"), merge_sha,
                                [base, head]) == tree, "Test merge tree differs")
        require(match[2] == merge_sha, "Different tested merge revisions")
        expected = expected_artifacts(workflow, attempt)
        assets = []
        if expected:
            artifacts = complete(read(f"{prefix}/actions/runs/{run_id}/artifacts?per_page=100"),
                                 "artifacts")
            selected = [a for a in artifacts if a["name"] in expected]
            require(len(selected) == len(expected) and {a["name"] for a in selected} == expected,
                    "Missing original full artifacts")
            for artifact in sorted(selected, key=lambda a: a["name"]):
                aid = artifact["id"]
                require(type(aid) is int and aid > 0 and aid not in artifact_ids
                        and artifact["expired"] is False
                        and DIGEST.fullmatch(artifact.get("digest") or "")
                        and type(artifact["size_in_bytes"]) is int and artifact["size_in_bytes"] > 0,
                        "Expired, duplicate or unverified artifact")
                artifact_ids.add(aid)
                assets.append({"id": aid, "name": artifact["name"], "digest": artifact["digest"]})
        reports.append({"workflow": workflow, "run": run_id, "attempt": attempt,
                        "impact_job": impact["id"], "jobs": len(jobs), "artifacts": assets})
    require(len(artifact_ids) == 5, "Incomplete original archive provenance")
    return {"schema": 1, "pr": number, "base": base, "head": head, "tested": merge_sha,
            "integrated": candidate, "tree": tree, "runs": reports}


def try_reuse(base, candidate):
    try:
        if not eligible_changes(base, candidate):
            return None, "Revision-sensitive, release, policy or unknown change"
        tree = git("rev-parse", candidate + "^{tree}").decode().strip()
        proof = verify(os.environ["GITHUB_REPOSITORY"], base, candidate, tree)
        return proof, "Exact previously qualified PR tree"
    except (OSError, ValueError, KeyError, TypeError, AttributeError, IndexError,
            subprocess.SubprocessError) as error:
        # Keep error text out of the log; remote responses may contain data.
        return None, f"Equivalence unavailable ({type(error).__name__})"
