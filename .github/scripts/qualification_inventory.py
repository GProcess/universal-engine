#!/usr/bin/env python3
"""Generate exact Git change inventories and conservative proof-reuse evidence."""
import argparse
import hashlib
import json
import re
import subprocess
import sys

from impact import classify, git

SHA = re.compile(r'[0-9a-f]{40}\Z')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def revision(value):
    require(SHA.fullmatch(value), 'Supply exact commit SHA values')
    require(git('rev-parse', '--verify', value + '^{commit}').decode().strip() == value,
            'Unresolved exact revision')
    return value


def inventory(base, candidate):
    base, candidate = revision(base), revision(candidate)
    # No renames: each removed or added path retains independent identity.
    raw = git('diff', '--raw', '--no-abbrev', '--no-renames', '-z', base, candidate, '--').split(b'\0')[:-1]
    require(len(raw) % 2 == 0, 'Invalid Git raw diff')
    stats = {}
    for entry in git('diff', '--numstat', '--no-renames', '-z', base, candidate, '--').split(b'\0'):
        if entry:
            added, removed, path = entry.decode('utf-8').split('\t', 2)
            stats[path] = [None if x == '-' else int(x) for x in (added, removed)]
    files = []
    for header, name in zip(raw[::2], raw[1::2]):
        old_mode, new_mode, old_oid, new_oid, status = header.decode('ascii').lstrip(':').split()
        path = name.decode('utf-8')
        patch = git('diff', '--no-ext-diff', '--no-renames', '--no-color', '--unified=0',
                    base, candidate, '--', ':(literal)' + path)
        hunks = re.findall(rb'(?m)^@@ (.*?) @@', patch)
        files.append({'path': path, 'status': status, 'old_mode': old_mode, 'new_mode': new_mode,
                      'old_blob': old_oid, 'new_blob': new_oid,
                      'added': stats[path][0], 'removed': stats[path][1],
                      'ranges': [x.decode('ascii') for x in hunks]})
    mode, reason = classify(base, candidate) if files else ('full', 'Empty diff')
    def tree(rev):
        return git('rev-parse', rev + '^{tree}').decode().strip()
    # Full tree is the conservative dependency closure: unknown inputs remain included.
    # This is source equivalence only, never environment or binary equivalence.
    base_tree, candidate_tree = tree(base), tree(candidate)
    return {'schema': 1, 'base': base, 'candidate': candidate, 'base_tree': base_tree,
            'candidate_tree': candidate_tree, 'source_tree_equal': base_tree == candidate_tree,
            'candidate_tree_sha256': hashlib.sha256(
                git('ls-tree', '-r', '-z', candidate)).hexdigest(),
            'impact': mode, 'impact_reason': reason, 'files': files,
            'added': sum(f['added'] or 0 for f in files),
            'removed': sum(f['removed'] or 0 for f in files),
            'binary_files': sum(f['added'] is None for f in files),
            'automatic_native_proof_reuse': False,
            'limitations': 'Exact source inventory only. Environment, toolchain, generated inputs, '
                           'test contracts, run identity and baseline success must be established separately.'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base')
    parser.add_argument('candidate')
    args = parser.parse_args()
    try:
        print(json.dumps(inventory(args.base, args.candidate), indent=2, sort_keys=True))
    except (ValueError, OSError, KeyError, subprocess.CalledProcessError) as error:
        print(f'Inventory refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
