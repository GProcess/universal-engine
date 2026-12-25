"""Conservative qualification impact assessment. No third-party dependencies."""

import json
import os
import posixpath
import re
import subprocess
import urllib.parse
import urllib.request
from pathlib import Path

from markdown_links import FENCE, LINK, markdown
from reuse_qualification import try_reuse

WORKFLOWS = {"ci.yml", "distribution.yml", "sanitizers.yml", "qualification.yml", "assurance.yml"}
SHA = re.compile(r"[0-9a-f]{40}\Z")

# These records describe past milestone evidence, not current product contracts.
# The additional lightweight path is only for a separate context annotation;
# every byte of the original evidence, including examples, remains unchanged.
HISTORICAL_RECORDS = frozenset({
    "docs/bootstrap-qualification.md",
    "docs/native-foundation-qualification.md",
    "docs/dynamic-foundation-qualification.md",
    "docs/execution-interaction-qualification.md",
    "docs/native-extension-integration-qualification.md",
    "docs/isolation-distributed-qualification.md",
    "docs/composition-recursive-qualification.md",
})
HISTORICAL_MARKER = "> **Historical context:** "
HISTORICAL_FOOTER = "> For current status, see the [roadmap](roadmap.md).\n\n"
HISTORICAL_LINE = r"[A-Za-z0-9][A-Za-z0-9 .,;:!?()'-]{0,117}"
HISTORICAL_NOTE = re.compile(
    re.escape(HISTORICAL_MARKER) + HISTORICAL_LINE + r"\n"
    + r"(?:> " + HISTORICAL_LINE + r"\n){0,4}"
    + re.escape(HISTORICAL_FOOTER)
)


def git(*args):
    return subprocess.check_output(["git", *args], stderr=subprocess.PIPE)


def blob(revision, path):
    return git("show", f"{revision}:{path}").decode("utf-8")


def historical_record(source):
    """Remove only a bounded, well-formed annotation directly after the H1.

    Return the original text and whether the annotation exists. A malformed
    reserved marker or unexpected leading structure cannot qualify lightly.
    """
    heading = re.match(r"\A# [^\r\n]+\n\n", source)
    if heading is None:
        return None
    rest = source[heading.end():]
    if not rest.startswith(HISTORICAL_MARKER):
        return source, False
    note = HISTORICAL_NOTE.match(rest)
    if note is None:
        return None
    return source[:heading.end()] + rest[note.end():], True


def historical_only(old, new):
    before, after = historical_record(old), historical_record(new)
    return (before is not None and after is not None
            and after[1] and before[0] == after[0])


def distinct_document_blobs(candidate):
    """No duplicate or nonregular Markdown files in the installed doc tree."""
    blobs = []
    for entry in git("ls-tree", "-r", "-z", candidate, "--", "docs").split(b"\0"):
        if not entry:
            continue
        header, path = entry.split(b"\t", 1)
        if path.endswith(b".md"):
            mode, kind, object_id = header.split()
            if mode != b"100644" or kind != b"blob":
                return False
            blobs.append(object_id)
    return len(blobs) == len(set(blobs))


def allowed(path, status):
    if path in HISTORICAL_RECORDS:
        return status == "M"
    if path in {"docs/universal-vision.md", "docs/roadmap.md"}:
        # Complete already contains these strategic documents. Membership changes and
        # canonical technical contract documents retain full qualification.
        return status == "M"
    return (path in {"README.md", "AGENTS.md"} and status == "M"
            or path.startswith("development/") and path.endswith(".md")
            and status in {"A", "M"})


def classify(base, candidate):
    """Compare exact Git trees, not a truncated event path list."""
    fields = git("diff", "--raw", "--no-renames", "-z", base, candidate, "--").split(b"\0")[:-1]
    if not fields or len(fields) % 2:
        return "full", "Empty or unexpected diff"
    changes = []
    for header, name in zip(fields[::2], fields[1::2]):
        old_mode, new_mode, _, _, status = header.decode("ascii").lstrip(":").split()
        path = name.decode("utf-8")
        if (not allowed(path, status) or new_mode != "100644"
                or old_mode not in {"000000", "100644"}):
            return "full", "Non-allowlisted change, deletion or file mode"
        changes.append((path, status))

    tree = set(git("ls-tree", "-r", "-t", "--name-only", "-z", candidate)
               .decode("utf-8").split("\0"))
    historical = False
    for path, status in changes:
        new_source = blob(candidate, path)
        old_source = blob(base, path) if status == "M" else ""
        if path in HISTORICAL_RECORDS:
            if not historical_only(old_source, new_source):
                return "full", "Historical record changed outside context annotation"
            historical = True
        new_blocks, prose = markdown(new_source)
        old_blocks = markdown(old_source)[0] if status == "M" else []
        if old_blocks != new_blocks:
            return "full", "Changed non-Mermaid fenced example"
        for target in LINK.findall(prose):
            parsed = urllib.parse.urlsplit(target)
            if parsed.scheme or parsed.netloc or not parsed.path or parsed.path.startswith("/"):
                continue
            resolved = posixpath.normpath(posixpath.join(
                posixpath.dirname(path), urllib.parse.unquote(parsed.path)))
            if resolved not in tree and resolved != ".":
                raise ValueError(f"{path}: missing relative link {target!r}")
    if historical and not distinct_document_blobs(candidate):
        return "full", "Ambiguous installed documentation inventory"
    git("diff", "--check", base, candidate, "--")
    if historical:
        return "documentation", "Allowlisted Markdown changes preserve historical evidence"
    return "documentation", "Allowlisted Markdown-only changes"


def revisions(event_name, event, candidate):
    if not SHA.fullmatch(candidate):
        return None
    if event_name == "pull_request":
        pr = event["pull_request"]
        base, head = pr["base"]["sha"], pr["head"]["sha"]
        if pr["base"]["ref"] != "main" or not all(SHA.fullmatch(x) for x in (base, head)):
            return None
        if git("rev-list", "--parents", "-n", "1", candidate).decode().split() != [candidate, base, head]:
            return None
        return base
    if event_name == "push" and event.get("ref") == "refs/heads/main":
        base = event.get("before", "")
        if (event.get("forced") or event.get("after") != candidate
                or not SHA.fullmatch(base) or base == "0" * 40):
            return None
        if subprocess.run(["git", "merge-base", "--is-ancestor", base, candidate],
                          check=False).returncode == 0:
            return base
    return None


def qualified_base(base):
    """Require successful push workflows for the exact prior main revision."""
    repo = os.environ["GITHUB_REPOSITORY"]
    query = urllib.parse.urlencode({"head_sha": base, "event": "push",
                                    "branch": "main", "per_page": 100})
    url = f"{os.environ['GITHUB_API_URL']}/repos/{repo}/actions/runs?{query}"
    request = urllib.request.Request(url, headers={
        "Authorization": "Bearer " + os.environ["GH_TOKEN"],
        "Accept": "application/vnd.github+json",
    })
    try:
        with urllib.request.urlopen(request, timeout=15) as response:
            data = json.load(response)
        if data["total_count"] > len(data["workflow_runs"]):
            return False
        latest = {}
        for run in data["workflow_runs"]:
            path = run.get("path", "").removeprefix(".github/workflows/")
            if (path not in WORKFLOWS or run["head_sha"] != base
                    or run["event"] != "push" or run["head_branch"] != "main"):
                continue
            order = (run["run_number"], run["run_attempt"])
            if path not in latest or order > latest[path][0]:
                latest[path] = (order, run["status"], run["conclusion"])
        return set(latest) == WORKFLOWS and all(
            row[1:] == ("completed", "success") for row in latest.values())
    except (OSError, ValueError, KeyError, TypeError):
        return False


def main():
    candidate = git("rev-parse", "HEAD").decode().strip()
    if candidate != os.environ["GITHUB_SHA"]:
        raise RuntimeError("Unexpected checkout revision")
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    try:
        base = revisions(os.environ["GITHUB_EVENT_NAME"], event, candidate)
    except (KeyError, subprocess.CalledProcessError):
        base = None
    mode, reason = "full", "Manual or uncertain revision"
    if base:
        mode, reason = classify(base, candidate)
        if mode == "documentation" and not qualified_base(base):
            mode, reason = "full", "Prior main qualification unavailable"
    # Reuse only on protected main integration, not PR or manual runs.
    if mode == "full" and base and os.environ["GITHUB_EVENT_NAME"] == "push":
        proof, reuse_reason = try_reuse(base, candidate)
        if proof is not None:
            mode, reason = "equivalent", reuse_reason
            print("Integration equivalence: " + json.dumps(proof, sort_keys=True))
        else:
            print("Integration equivalence refused: " + reuse_reason)
    print(f"Impact: {mode}; {reason}; base={base}; candidate={candidate}")
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        output.write(f"full={'true' if mode == 'full' else 'false'}\n")


if __name__ == "__main__":
    main()
