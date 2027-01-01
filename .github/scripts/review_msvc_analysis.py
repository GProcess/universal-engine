"""Review exact bounded external diagnostics; fail closed otherwise."""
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

SDK_ENABLED_WARNING = (
    r"C:\Program Files (x86)\Windows Kits\10\include\10.0.26100.0\um\ws2tcpip.h(1136)"
    " : warning C6101: Returning uninitialized memory '*Enabled'.  A successful path through "
    "the function does not set the named _Out_ parameter. : "
    "Lines: 1136, 1141, 1142, 1143, 1144, 1146, 1147, 1162, 1136"
)
# Exact pinned JSON header, same-run verified SHA-256 by HostTargets.cmake.
# Job 160534746644: two identical C6294 observations in byte_swap, an
# instantiated binary-reader path excluded by the host JSON-text contract.
# Preserve raw warnings; no analyzer checker is disabled.
JSON_WARNING = (
    r"D:\a\universal-engine\universal-engine\build\assurance-windows\host-json\json.hpp(12612)"
    " : warning C6294: Ill-defined for-loop.  Loop body not executed."
)
# Job 164650049948: the Development copy has the same verified 3.12.0
# bytes (Products.cmake checks both digests) and byte_swap diagnostic.
# Only JSON text is parsed. Keep the two location budgets independent.
DEVELOPMENT_JSON_WARNING = JSON_WARNING.replace("host-json", "development-json")
EXTERNAL_REVIEWS = {
    SDK_WARNING.casefold(): 1,
    SDK_ENABLED_WARNING.casefold(): 1,
    JSON_WARNING.casefold(): 2,
    DEVELOPMENT_JSON_WARNING.casefold(): 2,
}


def classify(lines):
    reviewed = []
    observed = {}
    unexpected = []
    for line in lines:
        if not WARNING.search(line):
            continue
        identity = line.strip().casefold()
        count = observed.get(identity, 0)
        if count < EXTERNAL_REVIEWS.get(identity, 0):
            observed[identity] = count + 1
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
