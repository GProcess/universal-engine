"""Deterministic source-group sharding and fail-closed provider receipt validation."""
import hashlib
import json
import os
import re
from collections import defaultdict

SHARDS = 4
# These exact sources require the Windows SDK and are analyzed by MSVC.
WINDOWS_ONLY_SOURCES = frozenset({
    ".github/scripts/openssl-probe/main.cpp",
    "examples/sdk-consumer/resource-windows-fixture/Main.cpp",
    "examples/sdk-consumer/windows-lpac-fixture/Main.cpp",
    "products/development/src/WindowsToolOperation.cpp",
    "products/tests/WindowsToolEvidenceTests.cpp",
    "products/tests/WindowsToolJobTests.cpp",
    "products/tests/WindowsToolOperationTests.cpp",
})
RECEIPT = "Analyzer shard receipt: "
SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")


def partition(tasks, count=SHARDS):
    """Keep all roles of a source together: diagnostic limits are per source."""
    if type(count) is not int or count < 1:
        raise ValueError("Invalid shard count")
    if len(set(tasks)) != len(tasks):
        raise ValueError("Duplicate analysis command")
    groups = defaultdict(list)
    for task in sorted(tasks):
        groups[task[2]].append(task)
    if len(groups) < count:
        raise ValueError("Too few independent analysis source groups")
    result = [[] for _ in range(count)]
    for _, group in sorted(groups.items(), key=lambda item: (-len(item[1]), item[0])):
        smallest = min(range(count), key=lambda index: (len(result[index]), index))
        result[smallest].extend(group)
    return [sorted(group) for group in result]


def plan_digest(tasks):
    return hashlib.sha256(json.dumps(sorted(tasks), ensure_ascii=True,
                                     separators=(",", ":")).encode("ascii")).hexdigest()


def validate_receipts(receipts, revision, count=SHARDS):
    if not SHA.fullmatch(revision) or len(receipts) != count:
        raise ValueError("Incomplete analyzer shard receipts")
    indices = set()
    common = None
    reviewed = 0
    for row in receipts:
        if set(row) != {"revision", "index", "plan", "counts", "commands", "configured",
                        "excluded", "compiler", "reviewed"}:
            raise ValueError("Unexpected analyzer receipt fields")
        idx, counts = row["index"], row["counts"]
        if (row["revision"] != revision or type(idx) is not int or not 0 <= idx < count
                or idx in indices or not DIGEST.fullmatch(row["plan"])
                or not isinstance(counts, list) or len(counts) != count
                or any(type(n) is not int or n <= 0 for n in counts)
                or type(row["commands"]) is not int or row["commands"] != counts[idx]
                or type(row["configured"]) is not int or not count <= row["configured"] <= sum(counts)
                or type(row["excluded"]) is not int or row["excluded"] != len(WINDOWS_ONLY_SOURCES)
                or not isinstance(row["compiler"], str) or not row["compiler"]
                or type(row["reviewed"]) is not int or row["reviewed"] < 0):
            raise ValueError("Invalid analyzer shard receipt")
        signature = (row["plan"], counts, row["configured"], row["excluded"], row["compiler"])
        if common is not None and signature != common:
            raise ValueError("Different analyzer command plans or compiler identities")
        common = signature
        indices.add(idx)
        reviewed += row["reviewed"]
    if indices != set(range(count)):
        raise ValueError("Missing analysis shard")
    return {"plan": common[0], "commands": sum(common[1]), "counts": common[1],
            "configured": common[2], "excluded": common[3], "compiler": common[4],
            "reviewed": reviewed}


def parse_receipt(log):
    rows = [line for line in log.splitlines() if RECEIPT in line]
    if len(rows) != 1:
        raise ValueError("Missing or ambiguous analyzer receipt")
    match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z " + re.escape(RECEIPT) + r"(\{.*\})", rows[0])
    if not match:
        raise ValueError("Malformed provider analyzer receipt")
    return json.loads(match[1])


def collect(repo, run_id, attempt, revision, read, read_logs):
    if (not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            or not re.fullmatch(r"[1-9][0-9]*", run_id)
            or not re.fullmatch(r"[1-9][0-9]*", attempt)):
        raise ValueError("Invalid provider identity")
    prefix = f"/repos/{repo}/actions"
    payload = read(f"{prefix}/runs/{run_id}/attempts/{attempt}/jobs?per_page=100")
    jobs = payload["jobs"]
    if payload["total_count"] != len(jobs):
        raise ValueError("Truncated job list")
    names = {f"Clang static analysis / shard {i}": i for i in range(SHARDS)}
    selected = [job for job in jobs if job["name"] in names]
    if len(selected) != SHARDS or {job["name"] for job in selected} != set(names):
        raise ValueError("Missing or duplicate analysis jobs")
    receipts = []
    ids = set()
    for job in selected:
        jid = job["id"]
        if (type(jid) is not int or jid <= 0 or jid in ids
                or job["status"] != "completed" or job["conclusion"] != "success"
                or not {"Analyze distinct compilation commands", "Preserve static analysis evidence"} <=
                    {step["name"] for step in job["steps"] if step["conclusion"] == "success"}):
            raise ValueError("Unsuccessful analyzer shard job or missing evidence")
        ids.add(jid)
        row = parse_receipt(read_logs(f"{prefix}/jobs/{jid}/logs"))
        if row["index"] != names[job["name"]]:
            raise ValueError("Analyzer receipt does not match job")
        receipts.append(row)
    return validate_receipts(receipts, revision)


if __name__ == "__main__":
    # Use the same bounded, read-only provider API client as integration proof.
    from reuse_qualification import data, logs

    if os.environ["IMPACT_RESULT"] != "success" or os.environ["SHARDS_RESULT"] != "success":
        raise RuntimeError("Analysis cannot pass without all shard and impact jobs")
    summary = collect(os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_RUN_ID"],
                      os.environ["GITHUB_RUN_ATTEMPT"], os.environ["GITHUB_SHA"], data, logs)
    print("Combined static analysis: " + json.dumps(summary, sort_keys=True))
