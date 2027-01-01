#!/usr/bin/env python3
"""Collect full qualification evidence and original provider artifacts.

Run independently of the candidate workflow, with read-only GitHub access
(GH_TOKEN if required). Never use a receipt to waive native qualification.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import urllib.parse
import urllib.request

from build_audit_manifest import SHA, require

API = 'https://api.github.com'
IMPACT = 'impact / Classify and validate changes'
EXPECTED = {
    'ci.yml': {IMPACT, 'Formatting', 'Linux / GCC / Without tests',
               *(f'Linux / {c} / {m}' for c in ('gcc', 'clang') for m in ('debug', 'release')),
               *(f'Windows / MSVC / {m}' for m in ('debug', 'release'))},
    'sanitizers.yml': {IMPACT, *(f'Sanitizers / {c}' for c in ('MSVC', 'GCC', 'Clang'))},
    'distribution.yml': {IMPACT, 'Distribution / Windows / MSVC',
                         'Distribution / Linux / GCC', 'Distribution / Linux / Clang',
                         *(f'Distribution work / Windows / MSVC / {role}' for role in
                           ('producer', 'installed', 'sdk', 'complete')),
                         *(f'Distribution work / Linux / {compiler} / {role}' for compiler in ('GCC', 'Clang')
                           for role in ('producer', 'installed', 'sdk', 'complete'))},
    'qualification.yml': {IMPACT, *(f'Qualification / {c}' for c in ('MSVC', 'GCC', 'Clang')),
                          *(f'Qualification work / MSVC / {m}' for m in
                            ('without-app', 'library-only', 'benchmark-native',
                             'benchmark-allocation', 'benchmark-timing', 'benchmark proof')),
                          *(f'Qualification work / GCC / {m}' for m in
                            ('without-app', 'library-only', 'benchmarks')),
                          *(f'Qualification work / Clang / {m}' for m in ('options', 'benchmarks'))},
    'assurance.yml': {IMPACT, 'Clang static analysis', 'MSVC native static analysis',
                      'Critical-path coverage', 'Bounded boundary fuzzing',
                      *(f'Clang static analysis / shard {i}' for i in range(4))},
}
OPENSSL_PRODUCER = 'openssl / Build authenticated OpenSSL'
for names in EXPECTED.values():
    names.add(OPENSSL_PRODUCER)
EXPECTED['optional-products.yml'] = {IMPACT, *(f'Optional products / {c}'
                                               for c in ('MSVC', 'GCC', 'Clang'))}
MAX_ZIP = 512 * 1024 * 1024


def request(path):
    req = urllib.request.Request(API + path, headers={
        'Accept': 'application/vnd.github+json', 'User-Agent': 'UE-qualification-audit',
        'X-GitHub-Api-Version': '2022-11-28'})
    # Do not forward the authorization header to signed artifact storage URLs.
    if token := os.environ.get('GH_TOKEN'):
        req.add_unredirected_header('Authorization', 'Bearer ' + token)
    return urllib.request.urlopen(req, timeout=60)


def data(path):
    with request(path) as response:
        return json.load(response)


def complete_list(payload, key):
    rows = payload[key]
    require(payload['total_count'] == len(rows), f'Truncated provider list: {key}')
    return rows


def git(*args):
    return subprocess.check_output(['git', *args], stderr=subprocess.PIPE).decode().strip()


def seconds(start, end):
    if not start or not end:
        return None
    parse = lambda value: datetime.datetime.fromisoformat(value.replace('Z', '+00:00'))
    duration = (parse(end) - parse(start)).total_seconds()
    require(duration >= 0, 'Invalid provider timestamps')
    return duration


def collect(repository, head, revision, event, runs, directory):
    require(re.fullmatch(r'[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+', repository),
            'Invalid GitHub repository')
    require(SHA.fullmatch(head) and SHA.fullmatch(revision), 'Exact source SHA required')
    require(git('rev-parse', '--verify', head + '^{commit}') == head and
            git('rev-parse', '--verify', revision + '^{commit}') == revision,
            'Unknown Git commit')
    if event == 'push':
        require(head == revision, 'Push must use exact source head')
    else:
        parents = git('rev-list', '--parents', '-n', '1', revision).split()
        require(len(parents) == 3 and parents[-1] == head and
                git('rev-parse', head + '^{tree}') == git('rev-parse', revision + '^{tree}'),
                'PR source tree differs from exact candidate')
    prefix = f'/repos/{repository}/actions'
    require(set(runs) == set(EXPECTED) and len(set(runs.values())) == len(EXPECTED),
            'Missing or duplicate run identity')
    reports, artifacts, applications = [], [], []
    for workflow, run_id in runs.items():
        run = data(f'{prefix}/runs/{run_id}')
        require(run['id'] == run_id and run['head_sha'] == head and run['event'] == event
                and run['path'] == '.github/workflows/' + workflow
                and run['status'] == 'completed' and run['conclusion'] == 'success',
                f'Incorrect or non-successful workflow: {workflow}')
        if event == 'push':
            require(run['head_branch'] == 'main', 'Unexpected integration branch')
        attempt = run['run_attempt']
        jobs = complete_list(data(f'{prefix}/runs/{run_id}/attempts/{attempt}/jobs?per_page=100'), 'jobs')
        require(len(jobs) == len(EXPECTED[workflow]) and
                {job['name'] for job in jobs} == EXPECTED[workflow] and
                all(job['status'] == 'completed' and job['conclusion'] == 'success'
                    for job in jobs), f'Missing or failed full qualification jobs: {workflow}')
        reports.append({'workflow': workflow, 'id': run_id, 'attempt': attempt,
                        'queue_seconds': seconds(run.get('created_at'), run.get('run_started_at')),
                        'jobs': [{'id': j['id'], 'name': j['name'],
                                  'seconds': seconds(j.get('started_at'), j.get('completed_at'))}
                                 for j in jobs]})
        expected = {}
        if workflow == 'ci.yml':
            for c in ('GCC', 'MSVC'):
                expected[f'universal-engine-applications-{c}-{attempt}'] = (c.lower(), False)
        elif workflow == 'distribution.yml':
            for c, p in (('GCC', 'Linux'), ('Clang', 'Linux'), ('MSVC', 'Windows')):
                expected[f'universal-engine-{p}-{c}-{attempt}'] = (c.lower(), False)
        elif workflow == 'qualification.yml':
            for c in ('GCC', 'MSVC'):
                expected[f'universal-engine-library-only-{c}-{attempt}'] = (c.lower(), True)
        if expected:
            rows = complete_list(data(f'{prefix}/runs/{run_id}/artifacts?per_page=100'), 'artifacts')
            selected = [a for a in rows if a['name'] in expected]
            require(len(selected) == len(expected) and {a['name'] for a in selected} == set(expected),
                    'Incorrect artifact inventory')
            for artifact in selected:
                require(not artifact['expired'] and
                        re.fullmatch(r'sha256:[0-9a-f]{64}', artifact.get('digest') or ''),
                        'Missing or expired provider artifact')
                compiler, library = expected[artifact['name']]
                destination = applications if workflow == 'ci.yml' else artifacts
                destination.append({'id': artifact['id'], 'run_id': run_id,
                                    'file': f"github-actions-artifact-{artifact['id']}.zip",
                                    'sha256': artifact['digest'].removeprefix('sha256:'),
                                    'compiler': compiler, 'library_only': library})
    all_archives = artifacts + applications
    require(len(artifacts) == 5 and len(applications) == 2 and
            len({a['id'] for a in all_archives}) == 7, 'Expected seven independent artifact IDs')
    if directory is not None:
        directory.mkdir(parents=True, exist_ok=True)
        for artifact in all_archives:
            target = directory / artifact['file']
            if target.exists():
                require(target.is_file() and not target.is_symlink() and
                        target.stat().st_size <= MAX_ZIP and
                        hashlib.sha256(target.read_bytes()).hexdigest() == artifact['sha256'],
                        f'Existing file differs: {target.name}')
                continue
            with request(f"{prefix}/artifacts/{artifact['id']}/zip") as response:
                require(urllib.parse.urlsplit(response.geturl()).scheme == 'https',
                        'Non-HTTPS provider storage')
                blob = response.read(MAX_ZIP + 1)
            require(len(blob) <= MAX_ZIP and hashlib.sha256(blob).hexdigest() == artifact['sha256'],
                    'Downloaded archive digest mismatch')
            with target.open('xb') as output:
                output.write(blob)
    return {'schema': 1, 'repository': repository, 'head': head, 'revision': revision,
            'event': event, 'runs': reports, 'artifacts': artifacts, 'applications': applications}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('repository')
    parser.add_argument('head')
    parser.add_argument('revision')
    parser.add_argument('event', choices=('push', 'pull_request'))
    for workflow in EXPECTED:
        parser.add_argument('--' + workflow.removesuffix('.yml'), required=True, type=int)
    parser.add_argument('--download', type=Path)
    parser.add_argument('--provider-output', required=True, type=Path)
    parser.add_argument('--receipt-output', required=True, type=Path)
    args = parser.parse_args()
    try:
        runs = {w: getattr(args, w.removesuffix('.yml').replace('-', '_')) for w in EXPECTED}
        result = collect(args.repository, args.head, args.revision, args.event, runs, args.download)
        for path, obj in ((args.provider_output, result['artifacts']), (args.receipt_output, result)):
            with path.open('x', encoding='utf-8') as output:
                json.dump(obj, output, indent=2, sort_keys=True)
                output.write('\n')
    except (ValueError, KeyError, TypeError, OSError, subprocess.SubprocessError) as error:
        print(f'Provider receipt refused: {type(error).__name__}: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
