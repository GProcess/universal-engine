"""Regression controls for exact inventory and independent audit helpers."""
import hashlib
import io
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile

from analysis_shards import (WINDOWS_ONLY_SOURCES, collect, partition, plan_digest,
                             validate_receipts)
from audit_distributions import (library_only_parity, read_archive, safe_path,
                                 verify_documentation_links, verify_source)
from cache_probe import isolated_environment
from capacity_package import identity
from build_audit_manifest import build, package_groups, platform_inventory, release_identity
from qualification_inventory import inventory
from provider_receipt import EXPECTED, complete_list, seconds


class CapacityPairTests(unittest.TestCase):
    def test_only_bounded_single_link_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            original = root / "producer"
            original.write_bytes(b"fixture")
            self.assertEqual(identity(original), hashlib.sha256(b"fixture").hexdigest())
            alias = root / "alias"
            alias.hardlink_to(original)
            for path in (root, alias, original):
                with self.subTest(path=path.name), self.assertRaises(ValueError):
                    identity(path)
            alias.unlink()
            if os.name == "posix":
                alias.symlink_to(original)
                with self.assertRaises(ValueError):
                    identity(alias)
            for size in (0, 16 * 1024 * 1024 + 1):
                with original.open("wb") as stream:
                    stream.truncate(size)
                with self.subTest(size=size), self.assertRaises(ValueError):
                    identity(original)


class ReleaseIdentityTests(unittest.TestCase):
    def test_complete_identity(self):
        numeric = "project(Test\n    VERSION 1.0.0\n)\n"
        self.assertEqual(release_identity(numeric), "1.0.0")
        self.assertEqual(release_identity(numeric + 'set(UE_RELEASE_SUFFIX "")\n'), "1.0.0")
        self.assertEqual(release_identity(numeric + 'set(UE_RELEASE_SUFFIX "rc.1")\n'), "1.0.0-rc.1")
        for suffix in ('set(UE_RELEASE_SUFFIX "rc.0")', 'set(UE_RELEASE_SUFFIX "rc.01")',
                       'set(UE_RELEASE_SUFFIX "rc.1")\nset(UE_RELEASE_SUFFIX "")',
                       'set(UE_RELEASE_SUFFIX "rc.1" CACHE STRING "bad")'):
            with self.subTest(suffix=suffix), self.assertRaises(ValueError):
                release_identity(numeric + suffix + "\n")


class OpenSSLArtifactTests(unittest.TestCase):
    def test_signature_identity(self):
        from openssl_artifact import FINGERPRINT, check_signature
        signer = "A" * 40
        status = (f"[GNUPG:] GOODSIG {signer[-16:]} OpenSSL\n"
                  f"[GNUPG:] VALIDSIG {signer} 2026-12-01 1 0 4 0 1 10 00 {FINGERPRINT}\n")
        self.assertEqual(check_signature(status), signer)
        for rejected in (status.replace(FINGERPRINT, "B" * 40),
                         status + "[GNUPG:] REVKEYSIG X\n",
                         status + status, status.splitlines()[1], ""):
            with self.subTest(rejected=rejected), self.assertRaises(ValueError):
                check_signature(rejected)

    def test_exact_kit(self):
        from openssl_artifact import (FLAGS, FINGERPRINT, REQUIRED, SIGNATURE, SOURCE, VERSION,
                                      digest, json_bytes, validate)
        revision = "a" * 40
        files = {name: name.encode() for name in REQUIRED}
        manifest = {"schema": 1, "revision": revision, "run": "1", "attempt": "2",
                    "version": VERSION, "source": SOURCE, "signature": SIGNATURE,
                    "primary_key": FINGERPRINT, "signing_key": "A" * 40,
                    "flags": FLAGS, "compiler": "19.51.1.0",
                    "files": {name: digest(blob) for name, blob in files.items()}}
        payload = files | {"openssl.json": json_bytes(manifest)}
        self.assertEqual(validate(payload, revision, "1", "2")[1], files)
        for rejected in (payload | {"bin/openssl.exe": b"changed"},
                         payload | {"bin/unexpected.exe": b"unexpected"},
                         payload | {"../escape": b"escape"},
                         {name: blob for name, blob in payload.items() if name != "LICENSE.txt"},
                         payload | {"openssl.json": json_bytes(manifest | {"attempt": "3"})}):
            with self.subTest(keys=sorted(rejected)), self.assertRaises(ValueError):
                validate(rejected, revision, "1", "2")


    def test_same_run_provider_handoff(self):
        from unittest.mock import patch
        import openssl_artifact as kit
        from windows_distribution import make_zip

        revision = "a" * 40
        files = {name: name.encode() for name in kit.REQUIRED}
        manifest = {"schema": 1, "revision": revision, "run": "1", "attempt": "2",
                    "version": kit.VERSION, "source": kit.SOURCE, "signature": kit.SIGNATURE,
                    "primary_key": kit.FINGERPRINT, "signing_key": "A" * 40,
                    "flags": kit.FLAGS, "compiler": "19.51.1.0",
                    "files": {name: kit.digest(blob) for name, blob in files.items()}}
        inner = make_zip(files | {"openssl.json": kit.json_bytes(manifest)})
        outer = make_zip({"openssl-kit.zip": inner})
        digest = kit.digest(outer)
        artifact = {"name": "openssl-windows-2", "id": 7, "expired": False,
                    "digest": "sha256:" + digest}

        class Response(io.BytesIO):
            def geturl(self):
                return "https://example.invalid/zip"

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            def consume(rows, blob, target, requested=digest):
                with patch.object(kit, "context", return_value=(revision, "1", "2")), \
                     patch.dict(os.environ, {"GITHUB_REPOSITORY": "example/repo"}), \
                     patch.object(kit, "data", return_value={"total_count": len(rows),
                                                           "artifacts": rows}), \
                     patch.object(kit, "request", side_effect=lambda path: Response(blob)):
                    kit.consume("7", requested, target)

            consume([artifact], outer, root / "valid")
            self.assertEqual({name: (root / "valid" / name).read_bytes() for name in files}, files)
            cases = [
                ([artifact | {"name": "openssl-windows-1"}], outer, digest),
                ([artifact | {"id": 8}], outer, digest),
                ([artifact | {"expired": True}], outer, digest),
                ([artifact, artifact], outer, digest),
                ([artifact], outer + b"bad", digest),
                ([artifact], outer, "f" * 64),
            ]
            for index, (rows, blob, requested) in enumerate(cases):
                target = root / str(index)
                with self.subTest(index=index), self.assertRaises(ValueError):
                    consume(rows, blob, target, requested)
                self.assertFalse(target.exists())


class OpenSSLQualificationCacheTests(unittest.TestCase):
    def test_exact_root_and_refusals(self):
        helper = Path(__file__).resolve().parents[2] / "cmake/QualificationOpenSSL.cmake"
        with tempfile.TemporaryDirectory(prefix="ue openssl ") as directory:
            work = Path(directory)
            root = work / "qualified"
            root.mkdir()
            sibling = work / "qualified-other"
            sibling.mkdir()
            outside = sibling / "libcrypto.lib"
            outside.touch()
            cache = work / "CMakeCache.txt"
            paths = {}
            for name in ("OPENSSL_INCLUDE_DIR", "LIB_EAY_DEBUG", "LIB_EAY_RELEASE",
                         "SSL_EAY_DEBUG", "SSL_EAY_RELEASE"):
                path = root / name
                if name == "OPENSSL_INCLUDE_DIR":
                    path.mkdir()
                else:
                    path.touch()
                paths[name] = path

            def check(entries, expected):
                cache.write_text("\n".join(f"{key}:FILEPATH={value.as_posix()}"
                                           for key, value in entries) + "\n", encoding="utf-8")
                result = subprocess.run(
                    ["cmake", f"-DUE_OPENSSL_CACHE={cache}", f"-DUE_OPENSSL_ROOT={root}",
                     "-P", str(helper)], capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode == 0, expected,
                                 result.stdout + result.stderr)

            check(paths.items(), True)
            check((paths | {"LIB_EAY_RELEASE": outside}).items(), False)
            check((paths | {"SSL_EAY_DEBUG": root / "missing.lib"}).items(), False)
            check([(key, value) for key, value in paths.items() if key != "LIB_EAY_DEBUG"], False)
            check([*paths.items(), ("SSL_EAY_RELEASE", paths["SSL_EAY_RELEASE"])], False)
            check((paths | {"OPENSSL_INCLUDE_DIR": root}).items(), False)
            if os.name != "nt":
                link = root / "escape.lib"
                link.symlink_to(outside)
                check((paths | {"LIB_EAY_RELEASE": link}).items(), False)


class ArchiveTests(unittest.TestCase):
    def archive(self, names):
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, 'w') as archive:
            for name in names:
                archive.writestr(name, b'contents')
        return buffer.getvalue()

    def test_paths(self):
        for name in ('../escape', '/absolute', 'x/../../escape', 'C:/absolute', 'a\\b', 'a.'):
            with self.subTest(name=name), self.assertRaises(ValueError):
                safe_path(name)
        self.assertEqual(read_archive(self.archive(['dir/file']), 'zip'), {'dir/file': b'contents'})

    def test_case_collision(self):
        with self.assertRaises(ValueError):
            read_archive(self.archive(['Foo', 'foo']), 'zip')

    def test_symlink(self):
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, 'w') as archive:
            member = zipfile.ZipInfo('link')
            member.create_system = 3
            member.external_attr = 0o120777 << 16
            archive.writestr(member, 'target')
        with self.assertRaises(ValueError):
            read_archive(buffer.getvalue(), 'zip')

    def test_library_metadata(self):
        path = 'share/UniversalEngine/build-info.txt'
        normal = {path: b'compiler=GNU\nsystem_version=kernel-a\n',
                  'lib/libue_core.a': b'a', 'include/test.hpp': b'same'}
        library = normal | {path: b'compiler=GNU\nsystem_version=kernel-b\n',
                            'lib/libue_core.a': b'b'}
        library_only_parity(normal, library, 'gcc')
        with self.assertRaises(ValueError):
            library_only_parity(normal, library | {path: b'compiler=Clang\nsystem_version=kernel-b\n'}, 'gcc')
        with self.assertRaises(ValueError):
            library_only_parity(normal, library | {'include/test.hpp': b'changed'}, 'gcc')

    def test_cache_refuses_preexisting_data(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            (work / 'untrusted').write_bytes(b'poisoned data')
            with self.assertRaises(ValueError):
                isolated_environment(work)
            (work / 'untrusted').unlink()
            env = isolated_environment(work)
            config = Path(env['CCACHE_CONFIGPATH']).read_text()
            self.assertIn('remote_storage =\n', config)
            self.assertIn('direct_mode = false\n', config)
            self.assertIn('compiler_check = content\n', config)
            with self.assertRaises(ValueError):
                isolated_environment(work)

    def test_hash(self):
        spec = {'algorithm': 'sha256', 'digest': hashlib.sha256(b'good').hexdigest()}
        verify_source(b'good', spec, 'test')
        with self.assertRaises(ValueError):
            verify_source(b'bad', spec, 'test')

    def test_documentation_links(self):
        prefix = 'share/UniversalEngine/docs/'
        files = {
            prefix + 'distribution-compatibility.md': b'# Compatibility\n',
            prefix + 'guide.md': (
                b'[local](distribution-compatibility.md#heading)\n'
                b'[external](https://example.invalid/docs)\n'
                b'[fragment](#heading)\n'
                b'```md\n[example](not-installed.md)\n```\n'
            ),
        }
        self.assertEqual(verify_documentation_links(files), 1)
        self.assertIsNone(verify_documentation_links({'share/UniversalEngine/usage.md': b''}))
        for target in ('missing.md', '../../missing.md', '/absolute.md',
                       'file:///local.md', '//host/path', '%5Cbad.md'):
            with self.subTest(target=target), self.assertRaises(ValueError):
                verify_documentation_links(files | {
                    prefix + 'guide.md': f'[bad]({target})'.encode('utf-8')
                })
        with self.assertRaises(ValueError):
            verify_documentation_links(files | {prefix + 'guide.md': b'```md\n'})

    def test_manifest(self):
        groups = package_groups('set(common_files\n "${UE_DATA_INSTALL_DIR}/LICENSE"\n)\n'
                                'set(runtime_files\n "${UE_BIN_DIR}/${UE_APP_NAME}"\n)\n'
                                'set(sdk_files\n "${UE_INCLUDE_DIR}/ue/Test.hpp"\n)\n')
        tree = {path: ('100644', 'blob', 'a' * 40)
                for path in ('LICENSE', 'include/ue/Test.hpp', 'docs/guide.md')}
        out = platform_inventory(groups, tree, 'linux', {})
        self.assertEqual(len(out['runtime']), 2)
        self.assertIn('share/UniversalEngine/docs/guide.md', out['complete'])
        groups['sdk_files'].append('${UE_DATA_INSTALL_DIR}/docs/guide.md')
        out = platform_inventory(groups, tree, 'linux', {})
        self.assertEqual(out['sdk']['share/UniversalEngine/docs/guide.md'],
                         out['complete']['share/UniversalEngine/docs/guide.md'])
        with self.assertRaises(ValueError):
            platform_inventory(groups, tree | {'include/ue/Extra.hpp': tree['LICENSE']}, 'linux', {})
        with self.assertRaises(ValueError):
            package_groups('set(common_files\n execute_process()\n)\n')
        groups['sdk_files'].append('${UE_PACKAGE_INSTALL_DIR}/UniversalEngineConfig.cmake')
        with self.assertRaises(ValueError):
            platform_inventory(groups, tree, 'linux', {})


class CurrentTreeTests(unittest.TestCase):
    def test_exact_package_manifest(self):
        rev = subprocess.check_output(['git', 'rev-parse', 'HEAD']).decode().strip()
        names = ('UniversalEngineConfig.cmake', 'UniversalEngineConfigVersion.cmake',
                 'UniversalEngineTargets.cmake', 'UniversalEngineTargets-release.cmake')
        reference = {p: {'lib/cmake/UniversalEngine/' + n: 'a' * 64 for n in names}
                     for p in ('linux', 'windows')}
        providers = [{'compiler': c, 'library_only': library, 'sha256': 'b' * 64,
                      'file': f'{c}-{library}.zip'}
                     for c, library in (('gcc', False), ('clang', False), ('msvc', False),
                                        ('gcc', True), ('msvc', True))]
        result = build(rev, providers, reference)
        self.assertEqual(result['revision'], rev)
        for platform in ('linux', 'windows'):
            profiles = result['inventories'][platform]
            host = 'bin/universal-engine-host' + ('.exe' if platform == 'windows' else '')
            for name in (host, 'share/UniversalEngine/licenses/nlohmann-json-3.12.0.txt',
                         'share/UniversalEngine/examples/host/config.json',
                         'share/UniversalEngine/examples/host/block-count.json',
                         'share/UniversalEngine/examples/host/capacity-plan.json',
                         'share/UniversalEngine/examples/host/capacity-request.json'):
                self.assertIn(name, profiles['runtime'])
                self.assertIn(name, profiles['complete'])
                self.assertNotIn(name, profiles['sdk'])
            capacity = {name for name in profiles['complete'] if '/capacity/' in name
                        or '/examples/host/receipt-' in name}
            self.assertEqual(len(capacity), 5)
            self.assertFalse(capacity.intersection(profiles['runtime']))
            self.assertFalse(capacity.intersection(profiles['sdk']))
            self.assertIn('include/ue/Version.hpp', profiles['sdk'])
            self.assertIn('share/UniversalEngine/docs/roadmap.md', profiles['complete'])
            self.assertTrue(set(profiles['runtime']) < set(profiles['complete']))
            self.assertTrue(set(profiles['sdk']) < set(profiles['complete']))
            prefix = 'share/UniversalEngine/docs/'
            self.assertIn(prefix + 'user-guide.md', profiles['runtime'])
            self.assertNotIn(prefix + 'user-guide.md', profiles['sdk'])
            self.assertIn(prefix + 'sdk-integration.md', profiles['sdk'])
            self.assertNotIn(prefix + 'sdk-integration.md', profiles['runtime'])
            self.assertNotIn(prefix + 'universal-vision.md', profiles['sdk'])
            self.assertIn(prefix + 'universal-vision.md', profiles['complete'])
            for profile in profiles.values():
                self.assertFalse(any(path.startswith('share/UniversalEngine/')
                                     and path.endswith('.md') and not path.startswith(prefix)
                                     for path in profile))
                files = {path: subprocess.check_output(
                    ['git', 'show', rev + ':' + path.removeprefix('share/UniversalEngine/')])
                    for path in profile if path.startswith(prefix) and path.endswith('.md')}
                self.assertGreater(verify_documentation_links(files), 0)
        with self.assertRaises(ValueError):
            build(rev, providers[:-1], reference)

    def test_provider_guards(self):
        self.assertEqual(sum(map(len, EXPECTED.values())), 62)
        self.assertIn('assurance.yml', EXPECTED)
        self.assertEqual(EXPECTED['optional-products.yml'], {
            'impact / Classify and validate changes', 'Optional products / MSVC',
            'Optional products / GCC', 'Optional products / Clang'})
        self.assertEqual(complete_list({'total_count': 1, 'jobs': [1]}, 'jobs'), [1])
        with self.assertRaises(ValueError):
            complete_list({'total_count': 2, 'jobs': [1]}, 'jobs')
        self.assertIsNone(seconds(None, None))
        self.assertEqual(seconds('2026-01-01T00:00:00Z', '2026-01-01T00:00:05Z'), 5)
        with self.assertRaises(ValueError):
            seconds('2026-01-01T00:00:05Z', '2026-01-01T00:00:00Z')


class AnalysisShardTests(unittest.TestCase):
    def setUp(self):
        self.tasks = [("/build", ("clang++-19", f"-DROLE={role}", name), name)
                      for name, count in (("a.cpp", 5), ("b.cpp", 3), ("c.cpp", 2),
                                          ("d.cpp", 2), ("e.cpp", 1))
                      for role in range(count)]
        groups = partition(self.tasks)
        self.receipts = [
            {"revision": "a" * 40, "index": index, "plan": plan_digest(self.tasks),
             "counts": list(map(len, groups)), "commands": len(group),
             "configured": 5, "excluded": len(WINDOWS_ONLY_SOURCES),
             "compiler": "clang reference", "reviewed": index}
            for index, group in enumerate(groups)]

    def test_partition(self):
        groups = partition(self.tasks)
        self.assertEqual(groups, partition(list(reversed(self.tasks))))
        self.assertEqual(sorted(self.tasks), sorted(task for group in groups for task in group))
        sources = [{task[2] for task in group} for group in groups]
        self.assertEqual(sum(map(len, sources)), len(set.union(*sources)))
        with self.assertRaises(ValueError):
            partition(self.tasks + [self.tasks[0]])
        with self.assertRaises(ValueError):
            partition(self.tasks, 6)

    def test_complete_receipts(self):
        self.assertEqual(validate_receipts(self.receipts, "a" * 40)["commands"], len(self.tasks))
        for field, value in (("index", 1), ("plan", "b" * 64), ("commands", 99),
                             ("compiler", "different"), ("revision", "b" * 40),
                             ("counts", [1, 2, 3, 4]),
                             ("excluded", len(WINDOWS_ONLY_SOURCES) - 1),
                             ("excluded", len(WINDOWS_ONLY_SOURCES) + 1)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate_receipts([dict(self.receipts[0], **{field: value}), *self.receipts[1:]], "a" * 40)
        with self.assertRaises(ValueError):
            validate_receipts(self.receipts[:-1], "a" * 40)

    def test_provider_shard_gate(self):
        import json
        jobs = [{"name": f"Clang static analysis / shard {i}", "id": i + 1,
                 "status": "completed", "conclusion": "success",
                 "steps": [{"name": name, "conclusion": "success"} for name in
                           ("Analyze distinct compilation commands", "Preserve static analysis evidence")]}
                for i in range(4)]
        def read(path):
            return {"total_count": len(jobs), "jobs": jobs}
        def log(path):
            index = int(path.split("/")[-2]) - 1
            return "2026-12-25T00:00:00.1Z Analyzer shard receipt: " + json.dumps(self.receipts[index])
        self.assertEqual(collect("example/repo", "1", "1", "a" * 40, read, log)["commands"],
                         len(self.tasks))
        jobs[0]["conclusion"] = "skipped"
        with self.assertRaises(ValueError):
            collect("example/repo", "1", "1", "a" * 40, read, log)
        jobs[0]["conclusion"] = "success"
        with self.assertRaises(ValueError):
            collect("example/repo", "1", "1", "a" * 40, read, lambda path: log(path) + "\n" + log(path))
        jobs.pop()
        with self.assertRaises(ValueError):
            collect("example/repo", "1", "1", "a" * 40, read, log)


class InventoryTests(unittest.TestCase):
    def test_exact_changes(self):
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as directory:
            try:
                os.chdir(directory)
                def git(*args):
                    return subprocess.check_output(['git', *args]).decode().strip()
                git('init', '-q')
                git('config', 'user.email', 'test@example.invalid')
                git('config', 'user.name', 'Test')
                Path('file.cpp').write_text('int x;\n', encoding='utf-8')
                git('add', '.')
                git('commit', '-qm', 'base')
                base = git('rev-parse', 'HEAD')
                Path('file.cpp').write_text('int y;\nint z;\n', encoding='utf-8')
                git('add', '.')
                git('commit', '-qm', 'candidate')
                head = git('rev-parse', 'HEAD')
                report = inventory(base, head)
                self.assertEqual((report['added'], report['removed']), (2, 1))
                self.assertFalse(report['source_tree_equal'])
                self.assertFalse(report['automatic_native_proof_reuse'])
                self.assertEqual(report['impact'], 'full')
                self.assertTrue(inventory(head, head)['source_tree_equal'])
                with self.assertRaises(ValueError):
                    inventory('HEAD', head)
            finally:
                os.chdir(old)


if __name__ == '__main__':
    unittest.main()
