#!/usr/bin/env python3
"""export_public.py: history-free snapshot, private paths and the content gate; offline only.

python3 -I project/tests/test_export_public.py
"""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

R = Path(__file__).resolve().parents[2]
SCRIPT = R / 'project/scripts/export_public.py'
LINK = '1' * 40


class ExportPublic(unittest.TestCase):
    @classmethod
    def src(c, files):
        """Build a committed source tree from {path: content|None (dir)}."""
        tmp = tempfile.TemporaryDirectory(prefix='export-public-')
        root = Path(tmp.name) / 'src'
        (root / 'project/scripts').mkdir(parents=True)
        (root / 'project/scripts/export_public.py').write_bytes(SCRIPT.read_bytes())
        # Uninitialized submodule directory for the gitlink below.
        (root / 'sources/x').mkdir(parents=True)
        for name, text in files.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            if text is None:
                path.mkdir()
            else:
                path.write_text(text)
        env = dict(os.environ, GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@example.invalid',
                   GIT_COMMITTER_NAME='t', GIT_COMMITTER_EMAIL='t@example.invalid')
        git(root, 'init', '-q', env=env)
        git(root, 'update-index', '--add', '--cacheinfo', '160000,%s,sources/x' % LINK, env=env)
        git(root, 'add', '-A', '-f', env=env)
        git(root, 'commit', '-q', '-m', 'fixture', env=env)
        return tmp, root

    def export(c, root, name='out'):
        # Run the copy inside the fixture: the script locates the tree from its own path.
        script = root / 'project/scripts/export_public.py'
        out = root.parent / name
        return subprocess.run(['python3', '-I', str(script), '--out', str(out)],
                              text=True, capture_output=True), out

    def test_snapshot_is_head_minus_private_paths(self):
        files = {
            'README.md': 'public\n',
            '.gitignore': 'ignored\n',
            'ignored': 'tracked but matches .gitignore\n',
            'dir/tool.sh': '#!/bin/sh\necho hi\n',
            'AGENTS.md': 'internal rules\n',
            'project/docs/CURRENT-STATUS.md': 'internal status\n',
            'project/docs/xpon-enable.md': 'public doc\n',
            'project/provenance/quarantine/legacy.patch': 'internal\n',
        }
        tmp, root = self.src(files)
        self.addClassCleanup(tmp.cleanup)
        os.chmod(root / 'dir/tool.sh', 0o755)
        git(root, 'add', 'dir/tool.sh')
        git(root, 'commit', '-q', '-m', 'mode')
        result, out = self.export(root)
        self.assertEqual(result.returncode, 0, result.stderr)
        rows = {}
        for line in git(out, 'ls-files', '-s').splitlines():
            meta, path = line.split('\t', 1)
            mode, sha, stage = meta.split()
            rows[path] = (mode, sha)
        self.assertEqual(sorted(rows), ['.gitignore', 'README.md', 'dir/tool.sh',
                                        'ignored', 'project/docs/xpon-enable.md',
                                        'project/scripts/export_public.py',
                                        'sources/x'])
        self.assertEqual(rows['sources/x'], ('160000', LINK))
        self.assertEqual(rows['dir/tool.sh'][0], '100755')
        self.assertEqual(rows['README.md'][1], git(root, 'rev-parse', 'HEAD:README.md').strip())
        self.assertEqual(git(out, 'rev-list', '--count', 'HEAD').strip(), '1')
        self.assertEqual(git(out, 'rev-parse', '--abbrev-ref', 'HEAD').strip(), 'source-1.0')
        self.assertIn('Orangeyoo', git(out, 'log', '-1', '--format=%an <%ae>'))
        self.assertEqual(git(out, 'status', '--porcelain'), '')
        self.assertFalse((out / 'AGENTS.md').exists())
        self.assertFalse((out / 'project/docs/CURRENT-STATUS.md').exists())

    def test_gate_refuses_machine_paths_and_leaves_no_commit(self):
        tmp, root = self.src({'README.md': 'ok\n', 'notes.txt': 'run from /work/xg2010g\n'})
        self.addClassCleanup(tmp.cleanup)
        result, out = self.export(root)
        self.assertEqual(result.returncode, 1)
        self.assertIn('local checkout path', result.stderr)
        self.assertIn('notes.txt', result.stderr)
        # Refused before the commit step: the output repository has no HEAD.
        head = subprocess.run(['git', '-C', str(out), 'rev-parse', '--verify', '-q', 'HEAD'],
                              capture_output=True)
        self.assertNotEqual(head.returncode, 0)

    def test_gate_refuses_private_keys_and_host_names(self):
        for label, text in (
                ('private key block', '-----BEGIN RSA PRIVATE KEY-----\n'),
                ('build host distro', 'inside WSL XR1710G-Build\n'),
                ('build host name', 'built on BF-202610261648\n'),
                ('windows user profile', r'copied from C:\Users\someone')) :
            with self.subTest(label=label):
                tmp, root = self.src({'README.md': 'ok\n', 'notes.txt': text})
                self.addClassCleanup(tmp.cleanup)
                result, _ = self.export(root, name='out-' + label.replace(' ', '-'))
                self.assertEqual(result.returncode, 1)
                self.assertIn(label, result.stderr)

    def test_upstream_paths_do_not_trip_the_gate(self):
        tmp, root = self.src({'README.md': 'ok\n',
                              'p.patch': "make[4]: Entering directory '/home/runner/work/OP/openwrt'\n",
                              'doc.md': 'networking framework\n'})
        self.addClassCleanup(tmp.cleanup)
        result, _ = self.export(root)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_dirty_tree_and_existing_output_are_refused(self):
        tmp, root = self.src({'README.md': 'ok\n'})
        self.addClassCleanup(tmp.cleanup)
        (root / 'uncommitted.txt').write_text('x')
        result, out = self.export(root)
        self.assertEqual(result.returncode, 1)
        self.assertIn('commit all source inputs', result.stderr)
        self.assertFalse(out.exists())
        git(root, 'add', 'uncommitted.txt')
        git(root, 'commit', '-q', '-m', 'x')
        result, out = self.export(root)
        self.assertEqual(result.returncode, 0, result.stderr)
        result, _ = self.export(root)
        self.assertEqual(result.returncode, 1)
        self.assertIn('already exists', result.stderr)


def git(cwd, *args, env=None):
    result = subprocess.run(['git', '-C', str(cwd), *args], env=env, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        raise RuntimeError('git %s: %s' % (' '.join(args[:2]), result.stderr.strip()))
    return result.stdout.strip()


if __name__ == '__main__':
    unittest.main()
