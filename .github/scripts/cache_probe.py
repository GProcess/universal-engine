#!/usr/bin/env python3
"""Measure a fresh local compiler cache without using it for qualification."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


CONFIG = ('compiler_check = content\ndirect_mode = false\n'
          'sloppiness =\nremote_storage =\nhard_link = false\n'
          'file_clone = false\nhash_dir = true\nmax_size = 512M\n')


def isolated_environment(work):
    """Fresh, private, per-job storage; do not restore or import any cache."""
    if not work.is_dir() or any(work.iterdir()):
        raise ValueError('Cache workspace must be new and empty')
    config = work / 'ccache.conf'
    config.write_text(CONFIG, encoding='utf-8')
    return {'CCACHE_DIR': str(work / 'cache'), 'CCACHE_CONFIGPATH': str(config)}


def probe(compiler):
    tool, driver = shutil.which('ccache'), shutil.which(compiler)
    if not tool or not driver:
        return {'status': 'unavailable', 'reason': 'Installed ccache or compiler absent'}
    tool, driver = str(Path(tool).resolve()), str(Path(driver).resolve())
    if any(Path(x).is_relative_to(Path.cwd().resolve()) for x in (tool, driver)):
        return {'status': 'refused', 'reason': 'Tool executable inside source checkout'}
    msvc = Path(driver).name.lower() in ('cl', 'cl.exe')
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith('CCACHE_')}
    with tempfile.TemporaryDirectory(prefix='ue-cache-probe-') as name:
        work = Path(name)
        env.update(isolated_environment(work))
        def run(*argv):
            return subprocess.check_output(argv, cwd=work, env=env, text=True,
                                           stderr=subprocess.STDOUT, timeout=30)
        (work / 'probe.cpp').write_text('#include "probe.hpp"\nint main() { return VALUE; }\n',
                                        encoding='utf-8')
        header = work / 'probe.hpp'
        header.write_text('#define VALUE 41\n', encoding='utf-8')
        obj = 'probe.obj' if msvc else 'probe.o'
        exe = 'probe.exe' if msvc else 'probe'
        flags = ['/nologo', '/O2', '/c', 'probe.cpp', '/Fo' + obj] if msvc else [
            '-O2', '-c', 'probe.cpp', '-o', obj]
        def hits():
            stats = run(tool, '--print-stats')
            return sum(int(p[1]) for line in stats.splitlines()
                       if len(p := line.split()) == 2 and 'hit' in p[0]
                       and 'preprocess' in p[0] and p[1].isdigit())
        def compile_once(extra=()):
            target = work / obj
            target.unlink(missing_ok=True)
            start = time.perf_counter()
            run(tool, driver, *flags, *extra)
            return time.perf_counter() - start, hashlib.sha256(target.read_bytes()).hexdigest()
        def execute(expected):
            if msvc:
                run(driver, '/nologo', obj, '/Fe' + exe)
            else:
                run(driver, obj, '-o', exe)
            result = subprocess.run([str(work / exe)], cwd=work, env=env, timeout=5)
            if result.returncode != expected:
                raise ValueError('Incorrect cached program output')
        run(tool, '--zero-stats')
        cold, cold_hash = compile_once()
        execute(41)
        initial = hits()
        warm, warm_hash = compile_once()
        execute(41)
        warm_hits = hits()
        if warm_hash != cold_hash or warm_hits <= initial:
            raise ValueError('No verified warm preprocessed cache hit')
        header.write_text('#define VALUE 42\n', encoding='utf-8')
        _, changed_hash = compile_once()
        execute(42)
        if changed_hash == cold_hash or hits() != warm_hits:
            raise ValueError('Header change did not invalidate cache')
        header.write_text('#ifndef VALUE\n#define VALUE 42\n#endif\n', encoding='utf-8')
        option = '/DVALUE=43' if msvc else '-DVALUE=43'
        before_flags = hits()
        _, flags_hash = compile_once((option,))
        execute(43)
        if flags_hash == changed_hash or hits() != before_flags:
            raise ValueError('Compiler option did not invalidate cache')
        return {'status': 'verified-local-probe', 'compiler': Path(driver).name,
                'compiler_sha256': hashlib.sha256(Path(driver).read_bytes()).hexdigest(),
                'cache_sha256': hashlib.sha256(Path(tool).read_bytes()).hexdigest(),
                'cold_seconds': cold, 'warm_seconds': warm, 'preprocessed_hits': warm_hits,
                'header_invalidation': True, 'flag_invalidation': True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('compiler')
    parser.add_argument('--prepare', type=Path, help='Fresh empty runner-local workspace')
    args = parser.parse_args()
    try:
        result = probe(args.compiler)
        if args.prepare is not None and result['status'] == 'verified-local-probe':
            result['environment'] = isolated_environment(args.prepare)
            result['launcher'] = str(Path(shutil.which('ccache')).resolve())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        result = {'status': 'refused', 'reason': type(error).__name__}
    result['qualification_objects_cached'] = False
    print(json.dumps(result, sort_keys=True))


if __name__ == '__main__':
    main()
