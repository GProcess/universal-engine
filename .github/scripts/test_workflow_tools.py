"""Regression controls for exact inventory and independent audit helpers."""
import hashlib
import io
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile

from audit_distributions import read_archive, safe_path, verify_source
from build_audit_manifest import package_groups, platform_inventory
from qualification_inventory import inventory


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

    def test_hash(self):
        spec = {'algorithm': 'sha256', 'digest': hashlib.sha256(b'good').hexdigest()}
        verify_source(b'good', spec, 'test')
        with self.assertRaises(ValueError):
            verify_source(b'bad', spec, 'test')

    def test_manifest(self):
        groups = package_groups('set(common_files\n "\${UE_DATA_INSTALL_DIR}/LICENSE"\n)\n'
                                'set(runtime_files\n "\${UE_BIN_DIR}/\${UE_APP_NAME}"\n)\n'
                                'set(sdk_files\n "\${UE_INCLUDE_DIR}/ue/Test.hpp"\n)\n')
        tree = {path: ('100644', 'blob', 'a' * 40)
                for path in ('LICENSE', 'include/ue/Test.hpp', 'docs/guide.md')}
        out = platform_inventory(groups, tree, 'linux', {})
        self.assertEqual(len(out['runtime']), 2)
        self.assertIn('share/UniversalEngine/docs/guide.md', out['complete'])
        with self.assertRaises(ValueError):
            platform_inventory(groups, tree | {'include/ue/Extra.hpp': tree['LICENSE']}, 'linux', {})
        with self.assertRaises(ValueError):
            package_groups('set(common_files\n execute_process()\n)\n')
        groups['sdk_files'].append('\${UE_PACKAGE_INSTALL_DIR}/UniversalEngineConfig.cmake')
        with self.assertRaises(ValueError):
            platform_inventory(groups, tree, 'linux', {})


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
