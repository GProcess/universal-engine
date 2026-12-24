#!/usr/bin/env python3
"""Independently verify downloaded UE distribution artifacts without extraction.

The manifest is supplied by the verifier, not by the artifacts being audited.
It must identify the exact revision, provider digests, archive names and paths,
and trusted hashes for every source-backed installed file. Generated files
have no source hash but still participate in inventory and parity checks.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import posixpath
import re
import stat
import sys
import tarfile
import time
from urllib.parse import unquote, urlsplit
import zipfile

from markdown_links import LINK, markdown

MAX_MEMBER = 128 * 1024 * 1024
MAX_TOTAL = 512 * 1024 * 1024
MAX_ENTRIES = 10000


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def git_blob(data):
    return hashlib.sha1(b'blob ' + str(len(data)).encode('ascii') + b'\0' + data).hexdigest()


def safe_path(name):
    if name.startswith('./'):
        name = name[2:]
    name = name.rstrip('/')
    if name in ('', '.'):
        return ''
    require(not name.startswith('/') and '\\' not in name and ':' not in name and
            all(part not in ('', '.', '..') and not part.endswith(('.', ' '))
                for part in name.split('/')) and
            all(ord(c) >= 32 and ord(c) != 127 for c in name), f'Unsafe path: {name!r}')
    return name


def read_archive(data, fmt):
    files, seen = {}, set()
    count = total = 0

    def accept(name, size, directory, reader):
        nonlocal count, total
        count += 1
        require(count <= MAX_ENTRIES, 'Archive entry limit exceeded')
        path = safe_path(name)
        if not path:
            require(directory, 'Non-directory root archive entry')
            return
        key = path.casefold()
        require(key not in seen, f'Duplicate archive path: {path}')
        seen.add(key)
        if directory:
            return
        require(0 <= size <= MAX_MEMBER, f'Invalid member size: {path}')
        total += size
        require(total <= MAX_TOTAL, 'Archive expansion limit exceeded')
        content = reader()
        require(len(content) == size, f'Truncated archive member: {path}')
        files[path] = content

    if fmt == 'zip':
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            for item in archive.infolist():
                kind = stat.S_IFMT(item.external_attr >> 16)
                require(kind in (0, stat.S_IFREG, stat.S_IFDIR), f'Special ZIP member: {item.filename}')
                require(not item.flag_bits & 1, f'Encrypted ZIP member: {item.filename}')
                require(kind != stat.S_IFDIR or item.is_dir(), f'Inconsistent directory: {item.filename}')
                accept(item.filename, item.file_size, item.is_dir(), lambda: archive.read(item))
    elif fmt == 'tar.gz':
        with tarfile.open(fileobj=io.BytesIO(data), mode='r|gz') as archive:
            for item in archive:
                require(item.isfile() or item.isdir(), f'Special TAR member: {item.name}')
                accept(item.name, item.size, item.isdir(), lambda: archive.extractfile(item).read())
    else:
        raise ValueError(f'Unsupported archive format: {fmt}')
    for path in files:
        parts = path.split('/')
        require(not any('/'.join(parts[:i]) in files for i in range(1, len(parts))),
                f'File used as directory: {path}')
    return files


def verify_source(data, spec, label):
    algorithm = spec['algorithm']
    digest = {'sha256': sha256, 'git-blob-sha1': git_blob}.get(algorithm)
    require(digest is not None, f'Unsupported source hash algorithm: {algorithm}')
    if digest(data) == spec['digest']:
        return
    require(spec.get('normalize_crlf', False) and digest(data.replace(b'\r\n', b'\n')) == spec['digest'],
            f'Source bytes mismatch: {label}')


def verify_documentation_links(files):
    """Check ordinary relative inline links in the canonical installed docs.

    External URLs and fragments are not fetched or anchor-validated.
    Legacy archive layouts retain their historical audit semantics.
    """
    prefix = 'share/UniversalEngine/docs/'
    if ('share/UniversalEngine/distribution-compatibility.md' in files or
            prefix + 'distribution-compatibility.md' not in files):
        return None
    count = 0
    for path, data in files.items():
        if not path.startswith(prefix) or not path.endswith('.md'):
            continue
        _, prose = markdown(data.decode('utf-8'))
        for target in LINK.findall(prose):
            parsed = urlsplit(target)
            if parsed.scheme in ('http', 'https', 'mailto'):
                continue
            require(not parsed.scheme and not parsed.netloc,
                    f'Unsupported documentation URL: {path}: {target}')
            if not parsed.path:
                continue
            relative = unquote(parsed.path)
            require(not relative.startswith('/') and '\\' not in relative,
                    f'Nonportable documentation path: {path}: {target}')
            resolved = posixpath.normpath(posixpath.join(posixpath.dirname(path), relative))
            require(resolved in files, f'Missing installed documentation link: {path}: {target}')
            count += 1
    return count


def library_only_parity(normal, library, compiler):
    """Independent runners may differ only in recorded host kernel revision."""
    require(set(normal) == set(library), f'Library-only inventory mismatch: {compiler}')
    binary = 'lib/ue_core.lib' if compiler == 'msvc' else 'lib/libue_core.a'
    metadata = 'share/UniversalEngine/build-info.txt'
    require(all(normal[n] == v for n, v in library.items() if n not in (binary, metadata)),
            f'Library-only non-library contents mismatch: {compiler}')
    def stable_fields(content):
        pairs = [line.split('=', 1) for line in content.decode('utf-8').splitlines()]
        fields = dict(pairs)
        require(len(fields) == len(pairs) and bool(fields.pop('system_version', None)),
                'Invalid independent-runner metadata')
        return fields
    require(stable_fields(normal[metadata]) == stable_fields(library[metadata]),
            f'Library-only build configuration mismatch: {compiler}')


def audit(manifest, directory):
    started = time.perf_counter()
    require(manifest.get('schema') == 1, 'Unknown audit manifest schema')
    revision = manifest['revision']
    require(re.fullmatch(r'[0-9a-f]{40}', revision), 'Invalid source revision')
    version = manifest['version']
    groups, results, portable = {}, [], {}
    required = {('gcc', False), ('clang', False), ('msvc', False), ('gcc', True), ('msvc', True)}
    require(len(manifest['artifacts']) == len(required), 'Expected five artifacts')
    for artifact in manifest['artifacts']:
        compiler = artifact['compiler']
        library_only = artifact['library_only']
        key = compiler, library_only
        require(key in required and key not in groups, f'Unexpected or duplicate artifact: {key}')
        filename = artifact['file']
        require(safe_path(filename) == filename and '/' not in filename, 'Unsafe outer artifact filename')
        path = directory / filename
        require(path.stat().st_size <= MAX_TOTAL, f'Outer archive too large: {filename}')
        outer = path.read_bytes()
        outer_hash = sha256(outer)
        require(outer_hash == artifact['sha256'], f'Provider SHA-256 mismatch: {filename}')
        members = read_archive(outer, 'zip')
        platform = 'windows' if compiler == 'msvc' else 'linux'
        fmt = 'zip' if platform == 'windows' else 'tar.gz'
        profiles = ('sdk',) if library_only else ('runtime', 'sdk', 'complete')
        expected_names = {f'universal-engine-{version}-{platform}-x64-{compiler}-release-{profile}.{fmt}'
                          for profile in profiles}
        require(set(members) == expected_names | {n + '.sha256' for n in expected_names},
                f'Outer inventory mismatch: {filename}')
        group, receipt = {}, {'file': filename, 'sha256': outer_hash, 'archives': {}}
        for profile in profiles:
            name = f'universal-engine-{version}-{platform}-x64-{compiler}-release-{profile}.{fmt}'
            inner = members[name]
            digest = sha256(inner)
            require(members[name + '.sha256'].decode('ascii').rstrip('\r\n') == f'{digest}  {name}',
                    f'Inner SHA-256 sidecar mismatch: {name}')
            files = read_archive(inner, fmt)
            expected = manifest['inventories'][platform][profile]
            require(set(files) == set(expected),
                    f'Inner inventory mismatch: {name}: missing={sorted(set(expected)-set(files))}, '
                    f'extra={sorted(set(files)-set(expected))}')
            meta_bytes = files['share/UniversalEngine/build-info.txt']
            pairs = [line.split('=', 1) for line in meta_bytes.decode('utf-8').splitlines()]
            meta = dict(pairs)
            require(len(meta) == len(pairs), f'Duplicate build metadata keys: {name}')
            checks = {'product': 'Universal Engine', 'version': version, 'source_revision': revision,
                      'source_state': 'clean', 'source_metadata_scope': 'configure-time snapshot',
                      'system': platform.title(), 'architecture': 'x64', 'configuration': 'Release',
                      'compiler': {'gcc': 'GNU', 'clang': 'Clang', 'msvc': 'MSVC'}[compiler],
                      'cpp_standard': '23', 'library_type': 'static'}
            require(all(meta.get(k) == v for k, v in checks.items()), f'Build metadata mismatch: {name}')
            require(all(meta.get(k) for k in ('compiler_version', 'cmake_version', 'system_version')),
                    f'Missing build metadata: {name}')
            text = {}
            for installed, spec in expected.items():
                if spec is not None:
                    verify_source(files[installed], spec, f'{name}:{installed}')
                    content = files[installed]
                    if spec.get('portable', True):
                        text[installed] = content.replace(b'\r\n', b'\n') if spec.get('normalize_crlf') else content
            if not library_only:
                prior = portable.setdefault(profile, text)
                require(prior == text, f'Portable content mismatch: {name}')
            links = verify_documentation_links(files)
            group[profile] = files
            receipt['archives'][profile] = {'sha256': digest, 'files': len(files),
                                            'source_files': len(text), 'metadata': meta}
            if links is not None:
                receipt['archives'][profile]['documentation_links'] = links
        if not library_only:
            for profile in ('runtime', 'sdk'):
                require(all(group['complete'].get(n) == v for n, v in group[profile].items()),
                        f'Shared file mismatch: {compiler}/{profile}')
        groups[key] = group
        results.append(receipt)
    require(set(groups) == required, 'Incomplete toolchain coverage')
    for compiler in ('gcc', 'msvc'):
        normal = groups[(compiler, False)]['sdk']
        library = groups[(compiler, True)]['sdk']
        library_only_parity(normal, library, compiler)
    return {'schema': 1, 'revision': revision, 'version': version, 'outer_artifacts': len(results),
            'inner_archives': sum(len(r['archives']) for r in results),
            'portable_source_files': {p: len(v) for p, v in portable.items()},
            'elapsed_seconds': round(time.perf_counter() - started, 3), 'artifacts': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    try:
        result = audit(json.loads(args.manifest.read_text(encoding='utf-8')), args.directory)
        receipt = json.dumps(result, indent=2, sort_keys=True) + '\n'
        if args.output:
            args.output.write_text(receipt, encoding='utf-8')
        else:
            print(receipt, end='')
    except (ValueError, KeyError, OSError, TypeError, zipfile.BadZipFile, tarfile.TarError) as error:
        print(f'Audit failed: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
