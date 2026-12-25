#!/usr/bin/env python3
"""Build a distribution audit manifest from an exact, independently trusted Git revision.

Provider input lists original artifact ZIP names and provider SHA-256 digests.
Optional reference hashes for generated CMake text must come from an independently
qualified build, not from the artifact being audited. Unknown package grammar fails.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

from audit_distributions import require, safe_path

SHA = re.compile(r'[0-9a-f]{40}\Z')
HASH = re.compile(r'[0-9a-f]{64}\Z')
DATA = 'share/UniversalEngine/'
CMAKE = 'lib/cmake/UniversalEngine/'
GROUPS = ('common_files', 'runtime_files', 'sdk_files')


def git(*args):
    return subprocess.check_output(['git', *args], stderr=subprocess.PIPE)


def inventory(revision):
    tree = {}
    for entry in git('ls-tree', '-r', '-z', revision).split(b'\0'):
        if not entry:
            continue
        header, name = entry.split(b'\t', 1)
        mode, kind, oid = header.decode('ascii').split()
        path = name.decode('utf-8')
        tree[path] = (mode, kind, oid)
    return tree


def source(tree, path):
    require(path in tree, f'Missing source file: {path}')
    mode, kind, oid = tree[path]
    require(mode in ('100644', '100755') and kind == 'blob' and SHA.fullmatch(oid),
            f'Unsupported source entry: {path}')
    return {'algorithm': 'git-blob-sha1', 'digest': oid, 'normalize_crlf': True}


def package_groups(text):
    """Parse only the canonical explicit CMake inventory grammar, never execute it."""
    groups = {}
    for group in GROUPS:
        blocks = re.findall(r'(?m)^set\(' + group + r'\s*\n(.*?)^\)', text, re.S | re.M)
        require(len(blocks) == 1, f'Missing or ambiguous inventory: {group}')
        paths = []
        for line in blocks[0].splitlines():
            match = re.fullmatch(r'\s*"([^"]+)"\s*', line)
            require(match is not None, f'Unsupported inventory expression: {line}')
            paths.append(match[1])
        require(len(paths) == len(set(paths)), f'Duplicate inventory expression: {group}')
        groups[group] = paths
    return groups


def platform_inventory(groups, tree, platform, generated):
    windows = platform == 'windows'
    substitutions = {'UE_DATA_INSTALL_DIR': DATA.rstrip('/'),
                     'UE_BIN_DIR': 'bin', 'UE_LIB_DIR': 'lib', 'UE_INCLUDE_DIR': 'include',
                     'UE_PACKAGE_INSTALL_DIR': CMAKE.rstrip('/'),
                     'UE_APP_NAME': 'universal-engine.exe' if windows else 'universal-engine',
                     'UE_LIBRARY_NAME': 'ue_core.lib' if windows else 'libue_core.a',
                     'config_name': 'release'}
    results = {}
    for group, items in groups.items():
        result = {}
        for item in items:
            def substitute(match):
                key = match.group(1)
                require(key in substitutions, f'Unknown install variable: {key}')
                return substitutions[key]
            installed = re.sub(r'\$\{([^}]+)\}', substitute, item)
            require('$' not in installed and safe_path(installed) == installed,
                    f'Invalid installed path: {installed}')
            require(installed not in result, f'Duplicate installed path: {installed}')
            if installed in (DATA + 'build-info.txt', 'bin/' + substitutions['UE_APP_NAME'],
                             'lib/' + substitutions['UE_LIBRARY_NAME']):
                spec = None
            elif installed.startswith(CMAKE):
                name = installed.removeprefix(CMAKE)
                require(name in ('UniversalEngineConfig.cmake', 'UniversalEngineConfigVersion.cmake',
                                 'UniversalEngineTargets.cmake', 'UniversalEngineTargets-release.cmake'),
                        f'Unknown generated CMake file: {installed}')
                digest = generated.get(platform, {}).get(installed)
                require(isinstance(digest, str) and HASH.fullmatch(digest),
                        f'Independent generated-text reference required: {platform}/{installed}')
                spec = {'algorithm': 'sha256', 'digest': digest, 'portable': False}
            elif installed.startswith('include/'):
                spec = source(tree, installed)
            elif installed == DATA + 'LICENSE':
                spec = source(tree, 'LICENSE')
            elif installed.startswith(DATA + 'docs/') and installed.endswith('.md'):
                spec = source(tree, installed.removeprefix(DATA))
            elif installed == DATA + 'usage.md':
                spec = source(tree, 'docs/initial-cli.md')
            elif installed.startswith(DATA + 'examples/'):
                spec = source(tree, installed.removeprefix(DATA))
            elif installed.startswith(DATA) and installed.endswith('.md'):
                spec = source(tree, 'docs/' + installed.removeprefix(DATA))
            else:
                raise ValueError(f'No trusted source mapping: {installed}')
            result[installed] = spec
        results[group] = result
    common, runtime, sdk = (results[group] for group in GROUPS)
    require(not (set(common) & set(runtime) or set(common) & set(sdk) or set(runtime) & set(sdk)),
            'Overlapping distribution components')
    docs = {DATA + path: source(tree, path) for path in tree
            if path.startswith('docs/') and path.endswith('.md')}
    # The canonical documentation paths belong to exactly one install component.
    # The complete inventory is the union, with only unassigned docs added.
    assigned = common | runtime | sdk
    require(all(assigned[path] == docs[path] for path in set(docs) & set(assigned)),
            'Conflicting documentation source mapping')
    require({path for path in tree if path.startswith('include/')} ==
            {path for path in sdk if path.startswith('include/')}, 'Header inventory mismatch')
    return {'runtime': common | runtime, 'sdk': common | sdk,
            'complete': common | runtime | sdk | docs}


def release_identity(cmake):
    versions = re.findall(r'(?m)^\s+VERSION (\d+\.\d+\.\d+)\s*
    require(SHA.fullmatch(revision), 'Supply an exact Git commit SHA')
    actual = git('rev-parse', '--verify', revision + '^{commit}').decode().strip()
    require(actual == revision, 'Unexpected source revision')
    tree = inventory(revision)
    package = git('show', revision + ':cmake/Package.cmake').decode('utf-8')
    cmake = git('show', revision + ':CMakeLists.txt').decode('utf-8')
    version = release_identity(cmake)
    groups = package_groups(package)
    required = {('gcc', False), ('clang', False), ('msvc', False), ('gcc', True), ('msvc', True)}
    keys = [(a['compiler'], a['library_only']) for a in artifacts]
    require(len(keys) == len(required) and set(keys) == required, 'Incomplete provider inventory')
    require(len({a['file'] for a in artifacts}) == len(keys), 'Duplicate provider filenames')
    for artifact in artifacts:
        require(HASH.fullmatch(artifact['sha256']), 'Missing provider SHA-256')
        require(safe_path(artifact['file']) == artifact['file'] and '/' not in artifact['file'],
                'Invalid artifact filename')
    return {'schema': 1, 'revision': revision, 'version': version, 'artifacts': artifacts,
            'inventories': {p: platform_inventory(groups, tree, p, generated)
                            for p in ('linux', 'windows')}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('revision')
    parser.add_argument('provider', type=Path)
    parser.add_argument('generated_reference', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    try:
        manifest = build(args.revision, json.loads(args.provider.read_text(encoding='utf-8')),
                         json.loads(args.generated_reference.read_text(encoding='utf-8')))
        args.output.write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    except (ValueError, KeyError, TypeError, OSError, subprocess.CalledProcessError) as error:
        print(f'Manifest refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
, cmake)
    declarations = re.findall(r'(?m)^set\(UE_RELEASE_SUFFIX[^\n]*
    require(SHA.fullmatch(revision), 'Supply an exact Git commit SHA')
    actual = git('rev-parse', '--verify', revision + '^{commit}').decode().strip()
    require(actual == revision, 'Unexpected source revision')
    tree = inventory(revision)
    package = git('show', revision + ':cmake/Package.cmake').decode('utf-8')
    cmake = git('show', revision + ':CMakeLists.txt').decode('utf-8')
    version = release_identity(cmake)
    groups = package_groups(package)
    required = {('gcc', False), ('clang', False), ('msvc', False), ('gcc', True), ('msvc', True)}
    keys = [(a['compiler'], a['library_only']) for a in artifacts]
    require(len(keys) == len(required) and set(keys) == required, 'Incomplete provider inventory')
    require(len({a['file'] for a in artifacts}) == len(keys), 'Duplicate provider filenames')
    for artifact in artifacts:
        require(HASH.fullmatch(artifact['sha256']), 'Missing provider SHA-256')
        require(safe_path(artifact['file']) == artifact['file'] and '/' not in artifact['file'],
                'Invalid artifact filename')
    return {'schema': 1, 'revision': revision, 'version': version, 'artifacts': artifacts,
            'inventories': {p: platform_inventory(groups, tree, p, generated)
                            for p in ('linux', 'windows')}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('revision')
    parser.add_argument('provider', type=Path)
    parser.add_argument('generated_reference', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    try:
        manifest = build(args.revision, json.loads(args.provider.read_text(encoding='utf-8')),
                         json.loads(args.generated_reference.read_text(encoding='utf-8')))
        args.output.write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    except (ValueError, KeyError, TypeError, OSError, subprocess.CalledProcessError) as error:
        print(f'Manifest refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
, cmake)
    require(len(versions) == 1, "Cannot establish exact numeric product version")
    if not declarations and "UE_RELEASE_SUFFIX" not in cmake:
        return versions[0]  # Historical numeric-only revisions.
    require(len(declarations) == 1, "Cannot establish exact release suffix")
    suffix = re.fullmatch(r'set\(UE_RELEASE_SUFFIX "((?:rc\.[1-9][0-9]*)?)"\)', declarations[0])
    require(suffix is not None, "Invalid release suffix")
    return versions[0] + ("-" + suffix[1] if suffix[1] else "")


def build(revision, artifacts, generated):
    require(SHA.fullmatch(revision), 'Supply an exact Git commit SHA')
    actual = git('rev-parse', '--verify', revision + '^{commit}').decode().strip()
    require(actual == revision, 'Unexpected source revision')
    tree = inventory(revision)
    package = git('show', revision + ':cmake/Package.cmake').decode('utf-8')
    cmake = git('show', revision + ':CMakeLists.txt').decode('utf-8')
    version = release_identity(cmake)
    groups = package_groups(package)
    required = {('gcc', False), ('clang', False), ('msvc', False), ('gcc', True), ('msvc', True)}
    keys = [(a['compiler'], a['library_only']) for a in artifacts]
    require(len(keys) == len(required) and set(keys) == required, 'Incomplete provider inventory')
    require(len({a['file'] for a in artifacts}) == len(keys), 'Duplicate provider filenames')
    for artifact in artifacts:
        require(HASH.fullmatch(artifact['sha256']), 'Missing provider SHA-256')
        require(safe_path(artifact['file']) == artifact['file'] and '/' not in artifact['file'],
                'Invalid artifact filename')
    return {'schema': 1, 'revision': revision, 'version': version, 'artifacts': artifacts,
            'inventories': {p: platform_inventory(groups, tree, p, generated)
                            for p in ('linux', 'windows')}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('revision')
    parser.add_argument('provider', type=Path)
    parser.add_argument('generated_reference', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    try:
        manifest = build(args.revision, json.loads(args.provider.read_text(encoding='utf-8')),
                         json.loads(args.generated_reference.read_text(encoding='utf-8')))
        args.output.write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    except (ValueError, KeyError, TypeError, OSError, subprocess.CalledProcessError) as error:
        print(f'Manifest refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
