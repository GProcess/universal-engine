"""Review the exact observed external SDK diagnostic; fail closed otherwise."""
import argparse
import json
from pathlib import Path
import re
import sys

WARNING = re.compile(r"\bwarning\s+(?:C|D|LNK)\d+\s*:", re.IGNORECASE)
# A dependency diagnostic, not an assertion that the vendor implementation is safe.
# Exact SDK version, location, message, trace and occurrence bound from job
# 159608421131. No project-owned diagnostic is covered by this entry.
SDK_WARNING = (
    r"C:\Program Files (x86)\Windows Kits\10\include\10.0.26100.0\um\ws2tcpip.h(968)"
    " : warning C6101: Returning uninitialized memory '*Mtu'.  A successful path through "
    "the function does not set the named _Out_ parameter. : "
    "Lines: 968, 973, 974, 975, 976, 978, 979, 994, 968"
)


def classify(lines):
    reviewed = []
    unexpected = []
    for line in lines:
        if not WARNING.search(line):
            continue
        if line.strip().casefold() == SDK_WARNING.casefold() and not reviewed:
            reviewed.append(line)
        else:
            unexpected.append(line)
    return {"reviewed_external": reviewed, "unexpected": unexpected}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    result = classify(args.log.read_text(encoding="utf-8-sig").splitlines())
    args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"MSVC diagnostics: {len(result['reviewed_external'])} reviewed external, "
          f"{len(result['unexpected'])} unexpected.")
    if result["unexpected"]:
        for line in result["unexpected"]:
            print(line, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
