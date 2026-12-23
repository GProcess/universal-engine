#!/usr/bin/env python3
"""Measure downloaded job logs without inferring missing queue durations."""
import argparse
import datetime
import json
from pathlib import Path
import re
import sys

STAMP = re.compile(r'^(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?Z) ')


def span(path):
    stamps = []
    with path.open(encoding='utf-8', errors='strict') as stream:
        for line in stream:
            match = STAMP.match(line)
            if match:
                stamps.append(datetime.datetime.fromisoformat(match[1].replace('Z', '+00:00')))
    if len(stamps) < 2 or stamps[-1] < stamps[0]:
        raise ValueError(f'No valid job log span: {path.name}')
    return stamps[0], stamps[-1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', type=Path)
    args = parser.parse_args()
    try:
        rows = [(p.name, *span(p)) for p in args.logs]
        if len(set(r[0] for r in rows)) != len(rows):
            raise ValueError('Duplicate job names')
        durations = [{'job': n, 'start': a.isoformat(), 'end': b.isoformat(),
                      'seconds': (b - a).total_seconds()} for n, a, b in rows]
        print(json.dumps({'jobs': durations,
                          'runner_log_seconds': sum(r['seconds'] for r in durations),
                          'wall_log_span_seconds': (max(r[2] for r in rows) -
                                                    min(r[1] for r in rows)).total_seconds(),
                          'queue_seconds': None,
                          'limitations': 'Log spans exclude unobserved queue time and are not billing data.'},
                         indent=2))
    except (OSError, ValueError) as error:
        print(f'Measurement refused: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
