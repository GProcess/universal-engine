"""Exact, auditable disposition of previously examined analyzer diagnostics.

No checker is disabled. A new diagnostic, changed source, excess occurrence,
unparsed warning, nonzero exit or different reference compiler fails closed.
"""
from collections import Counter
import json
from pathlib import Path
import re
import subprocess

WARNING = re.compile(r"^(.+):(\d+):(\d+): warning: (.+) \[([^\]]+)\]$")
REVIEW_PATH = Path(__file__).with_name("analysis_review.json")


def key(entry):
    return tuple(entry[field] for field in ("path", "line", "column", "message", "checker"))


def load_review():
    manifest = json.loads(REVIEW_PATH.read_text(encoding="utf-8"))
    if manifest["schema"] != 1:
        raise ValueError("Unknown analyzer review schema")
    return manifest


def review_warnings(records, results, root, manifest, compiler, blob):
    known = {}
    for entry in manifest["entries"]:
        identity = key(entry)
        if identity in known or not entry["rationale"] or not entry["sources"]:
            raise ValueError("Invalid or duplicate analyzer review entry")
        if any(not isinstance(n, int) or n < 1 for n in entry["sources"].values()):
            raise ValueError("Invalid analyzer occurrence limit")
        for path in (entry["path"], *entry["sources"]):
            if not re.fullmatch(r"[0-9a-f]{40}", manifest["blobs"].get(path, "")):
                raise ValueError("Missing reviewed source blob")
        known[identity] = entry

    observed = Counter()
    matched = []
    unexpected = []
    for index, record in enumerate(records):
        raw = (results / f"analyzer-{index:04}.log").read_text(encoding="utf-8")
        warnings = [line for line in raw.splitlines() if re.search(r"\bwarning:", line)]
        if len(warnings) != record["warnings"] or record["returncode"] != 0:
            unexpected.append({"source": record["source"], "reason": "Analyzer execution or count"})
        for line in warnings:
            diagnostic = WARNING.fullmatch(line)
            if diagnostic is None:
                unexpected.append({"source": record["source"], "diagnostic": line,
                                   "reason": "Unparsed warning"})
                continue
            path, row, column, message, checker = diagnostic.groups()
            resolved = (Path(record["directory"]) / path).resolve()
            if not resolved.is_relative_to(root):
                unexpected.append({"source": record["source"], "diagnostic": line,
                                   "reason": "External or unowned diagnostic"})
                continue
            relative = resolved.relative_to(root).as_posix()
            identity = (relative, int(row), int(column), message, checker)
            source = record["source"]
            entry = known.get(identity)
            observed[(identity, source)] += 1
            if (entry is None or source not in entry["sources"] or
                    observed[(identity, source)] > entry["sources"][source] or
                    compiler != manifest["compiler"] or
                    blob(relative) != manifest["blobs"][relative] or
                    blob(source) != manifest["blobs"][source]):
                unexpected.append({"source": source, "diagnostic": identity,
                                   "reason": "New, changed, excess or stale review"})
                continue
            matched.append({"source": source, "diagnostic": identity,
                            "rationale": entry["rationale"]})
    absent = []
    for identity, entry in known.items():
        for source, limit in entry["sources"].items():
            remaining = limit - observed[(identity, source)]
            if remaining > 0:
                absent.append({"source": source, "diagnostic": identity, "absent": remaining})
    return {"reference_compiler": manifest["compiler"], "compiler": compiler,
            "reviewed": matched, "unexpected": unexpected, "absent": absent}


def reference_controls(results):
    # A real leak must still be found; a paired release must not be reported.
    for name, body in (
        ("leak", "void probe() { int* p = new int(7); *p = 9; }\n"),
        ("release", "void probe() { int* p = new int(7); *p = 9; delete p; }\n"),
    ):
        source = results / f"control-{name}.cpp"
        source.write_text(body, encoding="utf-8")
        proc = subprocess.run(
            ["clang++-19", "--analyze", "-Xanalyzer", "-analyzer-output=text",
             "-std=c++23", str(source), "-o", "/dev/null"],
            text=True, capture_output=True, timeout=30, check=False)
        log = proc.stdout + proc.stderr
        (results / f"control-{name}.log").write_text(log, encoding="utf-8")
        if (proc.returncode != 0 or
                (name == "leak" and not re.search(r"warning: .*\[cplusplus.NewDeleteLeaks\]", log)) or
                (name == "release" and re.search(r"\bwarning:", log))):
            raise RuntimeError(f"Static analyzer reference control failed: {name}")
    print("Static analyzer positive/negative controls: OK")
