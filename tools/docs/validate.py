"""Read-only validation of the repository documentation profile (Python 3.10+)."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import stat
import sys
import unicodedata
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[2]
INDEX = "docs/metadata/index.json"
SCHEMA = "docs/metadata/schema.json"
HISTORY = "docs/evidence/ci.json"
BOUNDS = {
    "DD001": (5, 5, 3, 3, 3, 3, 3, 3),
    "DD002": (4, 6, 6, 5),
    "DD003": (5, 5, 5),
    "DD004": (5, 5, 6, 3, 3, 3, 3, 3, 3, 3, 3),
    "DD005": (3,) * 14,
    "DOC001": (3,) * 8,
}
EXPECTED = {
    cycle: {f"{cycle}-{chr(65 + group)}{i}" for group, count in enumerate(bounds)
            for i in range(1, count + 1)}
    for cycle, bounds in BOUNDS.items()
}
REQUIRED = set("""
root-README docs-README design-README metadata-README evidence-README glossary
AGENTS CONTRIBUTING SECURITY ROADMAP core-contracts system-provider runtime registry
platforms performance overview extensions ipc capabilities v0.1.0 security-architecture
threat-model capability-atlas subsystems local start host troubleshooting
validator docs_tests workflow example index schema history sizes native-time registry-time
integration local-review R1 R2 R3 008 009 010 011 012 task-012.1
""".split()) | set(BOUNDS) | {f"ADR{i:04}" for i in range(1, 12)}
REQUIRED.update("Foundation-" + n for n in
                "01 02 03 04 05 05.1 06 06.1 07 08 09 10 11.1 11.2 11.3".split())
STATUS = {
    "decision": "proposed accepted rejected superseded",
    "implementation": "planned partial implemented removed",
    "verification": "unverified partial verified failed",
    "availability": "experimental supported deprecated withdrawn",
}
KINDS = set("adr artifact capability decision design document evidence foundation section "
            "source task test".split())
EDGES = set("depends_on implements defined_by verified_by supersedes related_to introduced_in "
            "deprecated_in removed_in evidence refines".split())
FIELDS = {"id", "kind", "target", "title"}
TEXT = FIELDS | {"revision", "scope", "provenance", "cycle", "gap", "review"}
IDENT = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]*")
ANCHOR = re.compile(r'<a (?:id|name)="([^"]+)"></a>')
HEADING = re.compile(r"^ {0,3}(#{1,6})\s+(.+?)\s*$")
FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})(.*)")
LINK = re.compile(r"(!?)\[([^\[\]]*)\]\(\s*(?:<([^>]+)>|((?:[^()\s]|\([^()\n]*\))+))"
                  r'(?:\s+"[^"]*")?\s*\)')
CODE = re.compile(r"(?<!`)(`+)(?!`).*?(?<!`)\1(?!`)")


def unique(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f"duplicate JSON key {key}")
        obj[key] = value
    return obj


def slug(title):
    title = re.sub(r"\s+#+$", "", title)
    return "".join("-" if c == " " else c for c in title.lower()
                   if c in "-_ " or unicodedata.category(c)[0] in "LMN")


def valid_schema(schema):
    # Check agreement with our profile without interpreting arbitrary schema keywords.
    try:
        node = schema["$defs"]["node"]
        props = node["properties"]
        return (schema["required"] == ["version", "nodes"]
                and schema["properties"]["version"] == {"const": 1}
                and set(node["required"]) == FIELDS
                and set(props) == TEXT | EDGES | STATUS.keys() | {"cases", "aliases"}
                and props["kind"]["enum"] == sorted(KINDS)
                and all(props[k]["enum"] == s.split() for k, s in STATUS.items()))
    except (KeyError, TypeError):
        return False


def strings(value):
    return (isinstance(value, list) and bool(value)
            and all(isinstance(s, str) and IDENT.fullmatch(s) for s in value)
            and len(set(value)) == len(value))


def parse_graph(nodes):
    """Derive both views from one set of typed relationships."""
    forward, reverse = defaultdict(list), defaultdict(list)
    for key, node in nodes.items():
        for relation in sorted(EDGES | {"cases"}):
            for target in node.get(relation, []):
                forward[key].append((relation, target))
                reverse[target].append((relation, key))
    return forward, reverse


class Audit:
    def __init__(self, root):
        self.root = root
        self.diagnostics = []
        self.anchors = defaultdict(set)
        self.definitions = defaultdict(list)
        self.destinations = defaultdict(set)
        self.links = []
        self.docs = set()
        self.contents = {}
        self.names = {}
        self.nodes = {}
        self.aliases = {}
        self.cycles = {}
        self.diagrams = 0
        self.unresolved = set()

    def issue(self, rule, message, path=INDEX, line=None, severity="error"):
        self.diagnostics.append(dict(severity=severity, rule=rule, location=path,
                                     line=line, message=message))

    @staticmethod
    def check_component(path):
        info = path.lstat()
        if (stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0)
                & stat.FILE_ATTRIBUTE_REPARSE_POINT):
            raise ValueError

    def resolve(self, source, value, line=None, local=False):
        if not local and re.match(r"^(?:https?://|mailto:)", value, re.I):
            return None
        raw, _, fragment = value.partition("#")
        try:
            if re.search(r"%(?![0-9a-fA-F]{2})", value):
                raise ValueError
            path = unquote(raw, errors="strict")
            fragment = unquote(fragment, errors="strict")
            if local and (path != raw or any(p in ("", ".", "..") for p in path.split("/"))):
                raise ValueError
            if (path.startswith("/") or re.search(r'[:\\?*<>"|\x00-\x1f]', path)
                    or re.search(r"%[0-9a-fA-F]{2}", path)):
                raise ValueError
            parts = [] if local else source.split("/")[:-1]
            current = self.root.joinpath(*parts)
            for name in (path.split("/") if path else [source.split("/")[-1]]):
                if name in ("", "."):
                    continue
                if name == "..":
                    if not parts:
                        raise ValueError
                    parts.pop()
                    current = current.parent
                    continue
                if name.endswith((" ", ".")) or name.casefold() == ".git":
                    raise ValueError
                if current not in self.names:
                    self.names[current] = {p.name for p in current.iterdir()}
                if name not in self.names[current]:
                    raise FileNotFoundError
                current = current / name
                self.check_component(current)
                parts.append(name)
            if not current.is_file() and (local or not current.is_dir()):
                raise FileNotFoundError
            target = "/".join(parts)
        except (ValueError, OSError) as exc:
            self.issue("unsafe-path" if isinstance(exc, ValueError) else "missing-path",
                       f"Invalid or missing local target {value!r}", source, line)
            return None
        if fragment and fragment not in self.anchors.get(target, set()):
            self.issue("anchor", f"Unknown fragment {fragment} in {target}", source, line)
            return None
        return target

    def read(self, path):
        if path not in self.contents:
            try:
                self.contents[path] = (self.root / path).read_text(encoding="utf-8-sig")
            except (OSError, UnicodeError):
                self.issue("read", "Expected readable UTF-8", path)
                self.contents[path] = ""
        return self.contents[path]

    def data(self, path):
        if not self.resolve(path, path, local=True):
            return None
        try:
            return json.loads(self.read(path), object_pairs_hook=unique,
                              parse_constant=lambda x: int(x))
        except (ValueError, RecursionError) as exc:
            self.issue("json", str(exc), path, getattr(exc, "lineno", None))
            return None

    def scan(self):
        pending = [self.root]
        while pending:
            directory = pending.pop()
            for item in sorted(directory.iterdir()):
                if directory == self.root and item.name != "docs" and item.suffix != ".md":
                    continue
                path = item.relative_to(self.root).as_posix()
                if (item.is_symlink() or getattr(item.lstat(), "st_file_attributes", 0)
                        & stat.FILE_ATTRIBUTE_REPARSE_POINT):
                    self.issue("unsafe-path", "Linked files are outside the profile", path)
                    continue
                if not item.is_file() and not item.is_dir():
                    self.issue("unsafe-path", "Expected regular file or directory", path)
                    continue
                if item.is_dir():
                    pending.append(item)
                elif item.suffix == ".md":
                    self.docs.add(path)
                    self.markdown(path)
                elif item.suffix == ".json" and path not in (SCHEMA, INDEX, HISTORY):
                    self.data(path)
                elif item.suffix in (".csv", ".svg"):
                    self.read(path)
        inbound = set()
        for source, value, line in self.links:
            target = self.resolve(source, value, line)
            if target:
                fragment = unquote(value.partition("#")[2])
                self.destinations[source, line].add(target + ("#" + fragment if fragment else ""))
            if source != target:
                inbound.add(target)
        for path in sorted(self.docs - inbound - {"README.md"}):
            self.issue("orphan", "No incoming Markdown link", path, severity="warning")
        if self.diagrams:
            self.issue("visual", f"Review rendering and text equivalents for {self.diagrams} diagrams",
                       "docs/README.md", severity="warning")

    def markdown(self, path):
        fence = None
        anchors = self.anchors[path]
        explicit = None
        for line, raw in enumerate(self.read(path).splitlines(), 1):
            if fence:
                if re.fullmatch(r" {0,3}" + fence[0] + "{" + str(len(fence)) + r",}\s*", raw):
                    if lang == "mermaid":
                        self.diagrams += 1
                        for field in ("accTitle", "accDescr"):
                            if not any(re.match(r"\s*" + field + r":\s*\S", v) for v in body):
                                self.issue("mermaid", f"Missing {field}", path, start)
                    fence = None
                else:
                    body.append(raw)
                continue
            marker = FENCE.match(raw)
            if marker:
                fence, lang = marker.groups()
                start, body, lang = line, [], lang.strip().lower()
                explicit = None
                continue
            if not raw.strip():
                continue
            anchor = ANCHOR.fullmatch(raw.strip())
            if anchor:
                explicit = anchor[1]
                if explicit in anchors:
                    self.issue("duplicate-anchor", explicit, path, line)
                anchors.add(explicit)
                continue
            heading = HEADING.match(raw)
            if heading:
                title = heading[2]
                base = slug(LINK.sub(r"\2", title))
                candidate, suffix = base, 0
                while candidate in anchors:
                    suffix += 1
                    candidate = f"{base}-{suffix}"
                anchors.add(candidate)
                key = title.split()[0]
                if heading[1] == "###" and re.fullmatch(r"[A-Za-z]+\d+-[A-Za-z]\d+", key):
                    self.definitions[key].append((path, explicit, line))
            explicit = None
            visible = CODE.sub("code", raw)
            for match in LINK.finditer(visible):
                if match[1] and not match[2].strip():
                    self.issue("image", "Missing image alternative", path, line)
                self.links.append((path, match[3] or match[4], line))
            if re.search(r"\]\(", LINK.sub("", visible)):
                self.issue("markdown", "Malformed or unsupported inline link", path, line)
        if fence:
            self.issue("fence", "Unclosed code fence", path, start)

    def valid_node(self, node):
        if not isinstance(node, dict) or not FIELDS <= node.keys():
            return False
        for key, value in node.items():
            if key in TEXT:
                if not isinstance(value, str) or not value.strip():
                    return False
            elif key in STATUS:
                if value not in STATUS[key].split():
                    return False
            elif key in EDGES or key == "aliases":
                if not strings(value):
                    return False
            elif key == "cases":
                if not isinstance(value, dict) or not value or not all(map(strings, value.values())):
                    return False
            else:
                return False
        return IDENT.fullmatch(node["id"]) and node["kind"] in KINDS

    def index(self):
        data = self.data(INDEX)
        if (not isinstance(data, dict) or set(data) != {"version", "nodes"}
                or type(data["version"]) is not int or data["version"] != 1
                or not isinstance(data["nodes"], list)):
            self.issue("schema", "Expected version 1 and nodes array")
            return
        records = []
        counts = Counter()
        for pos, node in enumerate(data["nodes"]):
            if not self.valid_node(node):
                self.issue("schema", f"Invalid node at position {pos}")
                continue
            records.append(node)
            counts.update([node["id"], *node.get("aliases", [])])
        for key, count in counts.items():
            if count > 1:
                self.issue("duplicate-id", key)
        self.nodes = {n["id"]: n for n in records}
        self.aliases = {a: n["id"] for n in records for a in n.get("aliases", [])}
        for key in sorted(REQUIRED - self.nodes.keys()):
            self.issue("required", key)
        covered = set()
        self.resolved = {}
        for key, node in self.nodes.items():
            path = self.resolve(INDEX, node["target"], local=True)
            if path:
                self.resolved[key] = path
                if node["kind"] in ("document", "design", "adr"):
                    covered.add(path)
            if ((node.get("availability") == "supported"
                 and node.get("implementation") in ("planned", "removed"))
                    or (node.get("implementation") == "planned"
                        and node.get("verification") == "verified")
                    or (node.get("decision") == "superseded"
                        and not any(key in n.get("supersedes", []) for n in records))):
                self.issue("status", key)
        for path in sorted(self.docs - covered):
            self.issue("coverage", "Document missing from index", path)
        for cycle in EXPECTED:
            design = self.nodes.get(cycle, {})
            if not all(design.get(k) for k in ("scope", "provenance", "introduced_in", "depends_on")):
                self.issue("context", cycle)
        self.relationships()
        self.inventory(records)
        catalog = self.resolved.get("capabilities")
        if catalog:
            ids = re.findall(r"^\| `([a-z0-9._]+)`", self.read(catalog), re.M)
            if Counter(ids) != Counter(k for k, n in self.nodes.items()
                                       if n["kind"] == "capability" and
                                       self.resolved.get(k) == catalog):
                self.issue("catalog", "Capability rows and index disagree", catalog)

    def relationships(self):
        nodes = self.nodes
        self.forward, self.reverse = parse_graph(nodes)
        kinds = {"evidence": {"evidence"}, "cases": {"test"}, "deprecated_in": {"task"},
                 "removed_in": {"task"},
                 "verified_by": {"evidence", "test"}, "introduced_in": {"task"},
                 "defined_by": {"section", "design", "document", "adr"}}
        for key, node in nodes.items():
            for rel, target in self.forward[key]:
                if target not in nodes or (rel in kinds and nodes[target]["kind"] not in kinds[rel]):
                    self.unresolved.add(key)
                    self.issue("reference", f"{key} {rel} {target}")
                    continue
                if rel in ("supersedes", "refines") and nodes[target]["kind"] != node["kind"]:
                    self.issue("reference", f"Incompatible {rel} target {target}")
                if (rel, key) not in self.reverse[target]:
                    self.issue("inverse", f"{target} missing {rel} from {key}")
                if rel == "cases" and target in self.resolved:
                    path = self.resolved[target]
                    for case in node[rel][target]:
                        if not re.search(r"(?m)^\s*(?:void|bool|int|def)\s+" + re.escape(case)
                                         + r"\s*\(", self.read(path)):
                            self.unresolved.add(key)
                            self.issue("case", f"{key} missing {target}/{case}", path)
            for rel, origin in self.reverse[key]:
                if (rel, key) not in self.forward[origin]:
                    self.issue("inverse", f"Unexpected reverse link from {origin} to {key}")
            if node["kind"] == "evidence" and not self.reverse[key]:
                self.issue("evidence", f"Orphaned evidence {key}")
        for relation in ("supersedes", "refines", "depends_on"):
            # Remove roots iteratively so long chains do not consume the Python call stack.
            degree = Counter(t for k in nodes for t in nodes[k].get(relation, []))
            ready = [k for k in nodes if not degree[k]]
            while ready:
                key = ready.pop()
                for target in nodes[key].get(relation, []):
                    degree[target] -= 1
                    if not degree[target] and target in nodes:
                        ready.append(target)
            if any(degree.values()):
                self.issue("cycle", relation)

    def record_links(self, key, node, path, start):
        """Check the visible trace against the machine-readable one, within this entry."""
        lines = self.read(path).splitlines()
        destinations = set()
        cases = set()
        for number in range(start + 1, len(lines) + 1):
            raw = lines[number - 1]
            if HEADING.match(raw) or ANCHOR.fullmatch(raw.strip()):
                break
            for dest in self.destinations[path, number]:
                destinations.add(dest)
                cases.update((dest, name) for name in re.findall(r"`(\w+)`", raw))
        for rel, target in self.forward[key]:
            if target not in self.resolved or target == node.get("cycle"):
                continue
            dest = self.nodes[target]["target"]
            if dest not in destinations:
                self.issue("trace", f"{key} lacks link to {target}", path, start)
                return False
            if rel == "cases" and any((dest, name) not in cases for name in node[rel][target]):
                self.issue("trace", f"{key} case names disagree for {target}", path, start)
                return False
        return True

    def inventory(self, records):
        indexed = Counter(n["id"] for n in records if n["kind"] == "decision")
        defined = Counter({k: len(v) for k, v in self.definitions.items()})
        unresolved = self.unresolved
        for key in sorted(set(indexed) | set(defined)):
            node = self.nodes.get(key, {})
            cycle = key.partition("-")[0]
            defs = self.definitions[key]
            if indexed[key] != 1 or len(defs) != 1:
                self.issue("multiplicity", f"{key} defined {len(defs)}, indexed {indexed[key]}")
                unresolved.add(key)
                continue
            path, anchor, line = defs[0]
            if (node.get("cycle") != cycle or self.nodes.get(cycle, {}).get("kind") != "design"
                    or self.resolved.get(cycle) != path or anchor != key.lower()
                    or node["target"] != f"{path}#{anchor}"):
                self.issue("identity", key, path, line)
                unresolved.add(key)
            if cycle in EXPECTED and not self.record_links(key, node, path, line):
                unresolved.add(key)
            if (not all(node.get(f) for f in ("decision", "defined_by", "related_to", "evidence"))
                    or not any(node.get(f) for f in ("cases", "gap", "review"))
                    or (cycle in EXPECTED and node.get("decision") != "accepted")
                    or any(t not in self.resolved for _, t in self.forward[key])):
                self.issue("dimensions", key, path, line)
                unresolved.add(key)
        for cycle, expected in EXPECTED.items():
            scope = {k for k in set(indexed) | set(defined)
                     if k.partition("-")[0].upper() == cycle}
            missing = expected - (set(indexed) & set(defined))
            extra = scope - expected
            if missing or extra:
                self.issue("manifest", f"{cycle} missing {sorted(missing)}, unexpected {sorted(extra)}")
            self.cycles[cycle] = dict(expected=len(expected), defined=sum(defined[k] for k in scope),
                                      indexed=sum(indexed[k] for k in scope),
                                      duplicate=sum(defined[k] > 1 or indexed[k] > 1 for k in scope),
                                      missing=len(missing), unexpected=len(extra),
                                      unresolved=len(scope & unresolved))

    @staticmethod
    def valid_run(run):
        def seconds(value):
            return type(value) in (float, int) and 0 <= value < float("inf")

        if (not all(type(run.get(k)) is int and run[k] > 0 for k in ("pr", "run", "number"))
                or not isinstance(run.get("task"), str) or not run["task"]
                or not isinstance(run.get("sha"), str) or not re.fullmatch("[a-f0-9]{40}", run["sha"])
                or not strings(run.get("tests")) or not isinstance(run.get("jobs"), list)
                or not run["jobs"]):
            return False
        configs = set()
        for job in run["jobs"]:
            if (not isinstance(job, dict) or type(job.get("id")) is not int or job["id"] <= 0
                    or not all(isinstance(job.get(k), str) and job[k] for k in ("os", "preset"))
                    or not seconds(job.get("seconds")) or type(job.get("passed")) is not int
                    or job["passed"] != len(run["tests"]) or not isinstance(job.get("times"), list)
                    or len(job["times"]) != job["passed"] or not all(map(seconds, job["times"]))):
                return False
            configs.add((job["os"], job["preset"]))
        return len(configs) == len(run["jobs"])

    def history(self):
        runs = self.data(HISTORY)
        if not isinstance(runs, list) or not all(isinstance(r, dict) for r in runs):
            self.issue("history", "Expected an array of runs", HISTORY)
            return
        ids = set()
        for row in runs:
            if not self.valid_run(row):
                self.issue("history", "Malformed run, configuration or test counts", HISTORY)
                return
            for job in row["jobs"]:
                if job["id"] in ids:
                    self.issue("history", "Repeated job ID", HISTORY)
                ids.add(job["id"])
        known = [r for r in runs if r.get("pr") in range(2, 9)]
        # Freeze the inspected values, including test order, runner labels and displayed times.
        digest = hashlib.sha256(json.dumps(known, sort_keys=True).encode()).hexdigest()
        if digest != "c3ff04877df8d13ed663468023dcd079cb78a61b3f664827695bef0400cc559f":
            self.issue("history", "PR 2–8 job ledger differs from inspected record", HISTORY)
            return
        jobs, total = set(), 0
        for run in known:
            node = self.nodes.get("task-" + run["task"], {})
            if node.get("revision") != run["sha"]:
                self.issue("revision", run["task"])
            for job in run["jobs"]:
                jobs.add((run["pr"], run["run"], job["id"], job["os"], job["preset"]))
                total += job["passed"]
        if len(jobs) != 28 or len({j[2] for j in jobs}) != 28 or total != 280:
            self.issue("history", "Expected 28 distinct jobs and 280 passes", HISTORY)
        self.issue("history-gap", "Individual vote dates and raw local series unavailable",
                   "docs/evidence/README.md", severity="warning")

    def lookup(self, key):
        key = self.aliases.get(key, key)
        if key not in self.nodes:
            self.issue("lookup", f"Unknown ID {key}")
            return None

        def entries(edges):
            return [dict(relation=r, id=k, target=self.nodes.get(k, {}).get("target"))
                    for r, k in sorted(edges)]

        return dict(node=self.nodes[key], forward=entries(self.forward[key]),
                    reverse=entries(self.reverse[key]))

    def run(self, lookup: str | None = None):
        try:
            self.scan()
        except OSError:
            self.issue("read", "Cannot enumerate documentation", "docs")
        self.index()
        self.history()
        schema = self.data(SCHEMA)
        if not valid_schema(schema):
            self.issue("schema", "Invalid index schema", SCHEMA)
        result = self.lookup(lookup) if lookup else None
        self.diagnostics.sort(key=lambda d: (d["location"], d["line"] or 0, d["rule"], d["message"]))
        errors = sum(d["severity"] == "error" for d in self.diagnostics)
        return dict(diagnostics=self.diagnostics, cycles=self.cycles, lookup=result,
                    totals=dict(errors=errors, warnings=len(self.diagnostics) - errors,
                                documents=len(self.docs), links=len(self.links), nodes=len(self.nodes)))


def main(argv=None, root=ROOT):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--format", choices=["human", "json"], default="human")
    parser.add_argument("--lookup", metavar="ID")
    args = parser.parse_args(argv)
    report = Audit(root).run(args.lookup)
    if args.format == "json":
        print(json.dumps(report, sort_keys=True, allow_nan=False))
    else:
        for d in report["diagnostics"]:
            where = d["location"] + (f":{d['line']}" if d["line"] else "")
            print(where, d["severity"], d["rule"], d["message"])
        for name, row in [*report["cycles"].items(), ("total", report["totals"])]:
            print(name, *(f"{k}={v}" for k, v in row.items()))
        if item := report["lookup"]:
            print(item["node"]["id"], item["node"]["title"], item["node"]["target"])
            for direction in ("forward", "reverse"):
                for edge in item[direction]:
                    print(direction, edge["relation"], edge["id"], edge["target"])
    return int(bool(report["totals"]["errors"]))


if __name__ == "__main__":
    sys.exit(main())
