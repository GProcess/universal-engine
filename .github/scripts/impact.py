"""Conservative qualification impact assessment. No third-party dependencies."""

import json
import os
import posixpath
import re
import subprocess
import urllib.parse
import urllib.request
from pathlib import Path

from reuse_qualification import try_reuse

WORKFLOWS = {"ci.yml", "distribution.yml", "sanitizers.yml", "qualification.yml"}
SHA = re.compile(r"[0-9a-f]{40}\Z")
FENCE = re.compile(r"^ {0,3}(\x60{3,}|~{3,})(.*)$")
LINK = re.compile(r"(?<!!)\[[^\]\n]+\]\(([^()\s<>]+)\)")


def git(*args):
    return subprocess.check_output(["git", *args], stderr=subprocess.PIPE)


def blob(revision, path):
    return git("show", f"{revision}:{path}").decode("utf-8")


def markdown(source):
    """Return non-Mermaid fenced blocks and ordinary prose; reject open fences."""
    blocks, prose = [], []
    opening = None
    content = []
    for line in source.splitlines():
        match = FENCE.match(line)
        if opening is None:
            if match:
                opening = (match[1], match[2].strip())
                content = []
            else:
                prose.append(line)
        elif (match and match[1][0] == opening[0][0]
              and len(match[1]) >= len(opening[0]) and not match[2].strip()):
            if opening[1] != "mermaid":
                blocks.append((opening[1], tuple(content)))
            opening = None
        else:
            content.append(line)
    if opening is not None:
        raise ValueError("Unclosed Markdown fence")
    return blocks, "\n".join(prose)


def allowed(path, status):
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
    for path, status in changes:
        new_blocks, prose = markdown(blob(candidate, path))
        old_blocks = markdown(blob(base, path))[0] if status == "M" else []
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
    git("diff", "--check", base, candidate, "--")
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
