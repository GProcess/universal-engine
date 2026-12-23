#!/usr/bin/env python3
"""Check or apply the exact UE reference formatter, using tracked C/C++ files."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

VERSION = "19.1.7"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--formatter", default="clang-format")
    parser.add_argument("--fix", action="store_true")
    parser.add_argument("--base", help="Optional local change base; CI always checks the full tree")
    args = parser.parse_args()
    version = subprocess.check_output([args.formatter, "--version"], text=True).strip()
    if not version.endswith(" " + VERSION):
        raise SystemExit(f"Expected clang-format {VERSION}, got {version}")
    root = Path(subprocess.check_output(
        ["git", "rev-parse", "--show-toplevel"], text=True).strip())
    paths = subprocess.check_output(
        ["git", "ls-files", "-z", "--", "*.cpp", "*.hpp", "*.c", "*.h"], cwd=root)
    tracked = {name for name in paths.split(b"\0") if name}
    if args.base:
        base = subprocess.check_output(
            ["git", "rev-parse", "--verify", args.base + "^{commit}"], cwd=root).decode().strip()
        changed = set(subprocess.check_output(
            ["git", "diff", "--name-only", "--no-renames", "-z", base, "--"], cwd=root
        ).split(b"\0"))
        # A formatter configuration or attribute change invalidates every local formatting proof.
        if not any(Path(os.fsdecode(name)).name in
                   (".clang-format", "_clang-format", ".gitattributes") for name in changed):
            tracked &= changed
    else:
        base = "HEAD"
    files = ["./" + os.fsdecode(name) for name in sorted(tracked)]
    flags = ["-i"] if args.fix else ["--dry-run", "--Werror"]
    failed = False
    # Bound command line size for Windows as well as Linux.
    for start in range(0, len(files), 32):
        result = subprocess.run([args.formatter, *flags, *files[start:start + 32]], cwd=root)
        failed |= result.returncode != 0
    if not args.fix:
        failed |= subprocess.run(["git", "diff", "--check", base], cwd=root).returncode != 0
    print(f"Reference formatting: {len(files)} tracked files")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
