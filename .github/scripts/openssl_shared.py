#!/usr/bin/env python3
"""Resolve CI's original authenticated kit for the exact automatic candidate."""
import json
import os
from pathlib import Path
import re
import subprocess
import time
import urllib.parse

from provider_receipt import complete_list, data, request
from windows_distribution import require

PRIMARY = ".github/workflows/ci.yml"
SECONDARY = {".github/workflows/" + name + ".yml" for name in
             ("sanitizers", "qualification", "distribution", "assurance")}
PRODUCER = "openssl / Build authenticated OpenSSL"
IMPACT = "impact / Classify and validate changes"
SHA = re.compile(r"[0-9a-f]{40}\Z")
ID = re.compile(r"[1-9][0-9]*\Z")
DIGEST = re.compile(r"sha256:[0-9a-f]{64}\Z")
WAIT_SECONDS = 20 * 60
CONSUMER_WAIT_SECONDS = 60


class PendingInventory(ValueError):
    """A bounded provider page has not materialized its advertised rows yet."""


def live_list(path, key):
    payload = data(path)
    rows, count = payload[key], payload["total_count"]
    require(isinstance(rows, list) and type(count) is int and 0 <= count <= 100
            and len(rows) <= count, "Invalid or oversized provider inventory: " + key)
    if len(rows) < count:
        raise PendingInventory(f"Incomplete provider inventory: {key} ({len(rows)}/{count})")
    return complete_list(payload, key)


def positive(value):
    return type(value) is int and value > 0


def checkout_identity(revision, event_name, event, ref, repo_id, parents):
    require(SHA.fullmatch(revision) and positive(repo_id), "Invalid checkout identity")
    if event_name == "push":
        base, head, branch = event["before"], event["after"], "main"
        require(ref == event["ref"] == "refs/heads/main"
                and not event["forced"] and head == revision
                and parents and parents[0] == base, "Not an exact main push")
    elif event_name == "pull_request":
        pr = event["pull_request"]
        base, head, branch = pr["base"]["sha"], pr["head"]["sha"], pr["head"]["ref"]
        require(pr["base"]["ref"] == "main" and
                pr["base"]["repo"]["id"] == repo_id == pr["head"]["repo"]["id"]
                and positive(event["number"])
                and ref == f"refs/pull/{event['number']}/merge"
                and parents == [base, head], "Not an exact same-repository test merge")
    else:
        raise ValueError("Shared OpenSSL is restricted to automatic qualification")
    require(SHA.fullmatch(base) and base != "0" * 40 and SHA.fullmatch(head)
            and branch, "Invalid source/base identity")
    return {"revision": revision, "base": base, "head": head, "branch": branch,
            "event": event_name, "repo_id": repo_id}


def run_matches(run, identity, paths):
    return (run["path"] in paths and run["event"] == identity["event"]
            and run["head_sha"] == identity["head"]
            and run["head_branch"] == identity["branch"]
            and run["repository"]["id"] == identity["repo_id"]
            and run["head_repository"]["id"] == identity["repo_id"]
            and positive(run["id"]) and run["run_attempt"] == 1)


def candidate():
    repo = os.environ["GITHUB_REPOSITORY"]
    run = os.environ["GITHUB_RUN_ID"]
    repo_id = os.environ["GITHUB_REPOSITORY_ID"]
    require(re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo)
            and ID.fullmatch(run) and ID.fullmatch(repo_id)
            and os.environ["GITHUB_RUN_ATTEMPT"] == "1",
            "Invalid automatic consumer identity")
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    require(revision == os.environ["GITHUB_SHA"], "Wrong checked-out revision")
    commit = subprocess.check_output(["git", "cat-file", "-p", revision], text=True)
    parents = [line[7:] for line in commit.split("\n\n", 1)[0].splitlines()
               if line.startswith("parent ")]
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))
    identity = checkout_identity(revision, os.environ["GITHUB_EVENT_NAME"], event,
                                 os.environ["GITHUB_REF"], int(repo_id), parents)
    prefix = f"/repos/{repo}/actions"
    current = data(f"{prefix}/runs/{run}")
    require(current["id"] == int(run) and run_matches(current, identity, SECONDARY),
            "Wrong consumer workflow run")
    return prefix, identity, int(run)


def primary_run(prefix, identity, consumer):
    query = urllib.parse.urlencode({"head_sha": identity["head"],
                                    "event": identity["event"], "per_page": 100})
    rows = live_list(f"{prefix}/workflows/ci.yml/runs?{query}", "workflow_runs")
    selected = [run for run in rows if run["path"] == PRIMARY
                and run["event"] == identity["event"] and run["head_sha"] == identity["head"]
                and run["head_branch"] == identity["branch"]
                and run["repository"]["id"] == identity["repo_id"]
                and run["head_repository"]["id"] == identity["repo_id"]]
    require(len(selected) <= 1, "Ambiguous primary CI run")
    if not selected:
        return None
    run = selected[0]
    require(run_matches(run, identity, {PRIMARY}) and run["id"] != consumer
            and run.get("conclusion") not in {"cancelled", "skipped", "stale", "action_required"},
            "Invalid primary CI run or attempt")
    return run


def successful_job(job, required_steps):
    return (job["status"] == "completed" and job["conclusion"] == "success"
            and positive(job["id"]) and
            required_steps <= {step["name"] for step in job["steps"]
                               if step["status"] == "completed" and
                               step["conclusion"] == "success"})


def impact_log(prefix, job):
    with request(f"{prefix}/jobs/{job['id']}/logs") as response:
        require(urllib.parse.urlsplit(response.geturl()).scheme == "https",
                "Non-HTTPS provider log storage")
        blob = response.read(2 * 1024 * 1024 + 1)
    require(len(blob) <= 2 * 1024 * 1024, "Oversized impact log")
    return blob.decode("utf-8")


def verify_impact(log, identity):
    rows = [line for line in log.splitlines() if re.search(r"\bImpact: ", line)]
    require(len(rows) == 1, "Missing or ambiguous primary impact receipt")
    match = re.fullmatch(r"\d{4}-\d\d-\d\dT[0-9:.]+Z Impact: full; [^;\r\n]+; "
                         r"base=([0-9a-f]{40}); candidate=([0-9a-f]{40})", rows[0])
    require(match is not None and match[1] == identity["base"]
            and match[2] == identity["revision"], "Primary tested a different candidate")


def inspect(prefix, identity, run):
    run_id = run["id"]
    jobs = live_list(f"{prefix}/runs/{run_id}/attempts/1/jobs?per_page=100", "jobs")
    selected = {}
    for name in (PRODUCER, IMPACT):
        matches = [job for job in jobs if job["name"] == name]
        require(len(matches) <= 1, "Ambiguous primary job")
        if not matches or matches[0]["status"] != "completed":
            require(run["status"] != "completed", "Primary job missing or incomplete")
            return None
        selected[name] = matches[0]
    require(successful_job(selected[PRODUCER],
                           {"Authenticate source and build shared OpenSSL",
                            "Upload authenticated-source qualification kit"})
            and successful_job(selected[IMPACT],
                               {"Test impact policy", "Classify exact candidate"}),
            "Primary authentication or impact job failed")
    verify_impact(impact_log(prefix, selected[IMPACT]), identity)
    artifacts = live_list(f"{prefix}/runs/{run_id}/artifacts?per_page=100", "artifacts")
    found = [artifact for artifact in artifacts if artifact["name"] == "openssl-windows-1"]
    require(len(found) <= 1, "Ambiguous primary OpenSSL artifact")
    if not found:
        require(run["status"] != "completed", "Missing primary artifact")
        return None
    artifact = found[0]
    require(positive(artifact["id"]) and artifact["expired"] is False
            and DIGEST.fullmatch(artifact["digest"]), "Invalid primary artifact")
    return str(run_id), "1", str(artifact["id"]), artifact["digest"]


def verify_provider(run, attempt, artifact, digest):
    prefix, identity, consumer = candidate()
    start = time.monotonic()
    while True:
        try:
            primary = primary_run(prefix, identity, consumer)
            require(primary is not None and str(primary["id"]) == run and attempt == "1",
                    "Wrong shared producer run or attempt")
            receipt = inspect(prefix, identity, primary)
            require(receipt == (run, attempt, artifact, digest), "Shared provider receipt mismatch")
            return
        except PendingInventory as error:
            if time.monotonic() - start >= CONSUMER_WAIT_SECONDS:
                raise
            print(f"Waiting for complete shared provider inventory: {error}", flush=True)
            time.sleep(5)


def resolve():
    from openssl_artifact import load_kit

    prefix, identity, consumer = candidate()
    start = time.monotonic()
    while time.monotonic() - start < WAIT_SECONDS:
        try:
            primary = primary_run(prefix, identity, consumer)
            receipt = inspect(prefix, identity, primary) if primary else None
        except PendingInventory as error:
            print(f"Waiting for complete shared provider inventory: {error}", flush=True)
            receipt = None
        if receipt is not None:
            run, attempt, artifact, digest = receipt
            manifest, _, kit_digest = load_kit(identity["revision"], run, attempt,
                                               artifact, digest)
            print("Shared OpenSSL resolver receipt: " + json.dumps(
                {"revision": identity["revision"], "base": identity["base"],
                 "consumer_run": str(consumer), "provider_run": run,
                 "provider_attempt": attempt, "artifact": artifact, "digest": digest,
                 "kit_sha256": kit_digest, "compiler": manifest["compiler"],
                 "wait_seconds": round(time.monotonic() - start, 3)}, sort_keys=True))
            with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
                output.write(f"artifact-id={artifact}\nartifact-digest={digest}\n"
                             f"provider-run={run}\nprovider-attempt={attempt}\n")
            return
        time.sleep(15)
    raise ValueError("Primary authenticated OpenSSL kit unavailable; rerun all jobs to build independently")


if __name__ == "__main__":
    resolve()
