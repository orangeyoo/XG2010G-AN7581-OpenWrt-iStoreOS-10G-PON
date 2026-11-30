import hashlib
import json
import re
import unittest
from pathlib import Path

R = Path(__file__).resolve().parents[2]

KERNEL = R / 'target/linux/generic/kernel-6.18'
TARBALL = R / 'dl/linux-6.18.53.tar.xz'


def manifest(path):
    entries = []
    for item in sorted(path.rglob('*')):
        if item.is_file():
            entries.append((str(item.relative_to(R)), hashlib.sha256(item.read_bytes()).hexdigest()))
    blob = json.dumps(entries, sort_keys=True).encode()
    return hashlib.sha256(blob).hexdigest()


class KernelPinTest(unittest.TestCase):
    """The firmware kernel is the upstream 6.18.53 tarball plus the
    committed OpenWrt patch sets; the lock must pin exactly that and the
    build config must not pull any external git kernel."""

    @classmethod
    def setUpClass(cls):
        cls.lock = json.loads((R / 'project/source-lock.json').read_text())
        cls.kernel = cls.lock['kernel']
        version_file = KERNEL.read_text()
        cls.version = re.search(r'^LINUX_VERSION-6\.18 = (\S+)$', version_file, re.M).group(1)
        cls.hash_line = re.search(r'^LINUX_KERNEL_HASH-6\.18\.53 = ([0-9a-f]{64})$', version_file, re.M)
        cls.hash = cls.hash_line.group(1) if cls.hash_line else None

    def test_lock_schema_and_version(self):
        self.assertEqual(self.lock['schema'], 2)
        self.assertEqual(self.kernel['version'], '6.18.53')
        self.assertEqual(self.kernel['package_version'], '6.18.53')
        self.assertEqual(self.version, '.53')
        self.assertEqual(self.kernel['archive']['sha256'], self.hash)

    def test_lock_pins_patch_sets_and_configs(self):
        for name, want in self.kernel['patches'].items():
            directory = R / name
            self.assertTrue(directory.is_dir() and any(directory.iterdir()), name)
            self.assertEqual(manifest(directory), want, name)
        for name, want in self.kernel['configs'].items():
            self.assertEqual(hashlib.sha256((R / name).read_bytes()).hexdigest(), want, name)

    def test_makefile_lock_vars(self):
        mk = (R / 'project/source-lock.mk').read_text()
        self.assertIn('XG2010G_KERNEL_VERSION:=6.18.53', mk)
        self.assertIn('XG2010G_KERNEL_HASH:=' + self.hash, mk)
        patches = hashlib.sha256(json.dumps(self.kernel['patches'], sort_keys=True).encode()).hexdigest()
        self.assertIn('XG2010G_KERNEL_PATCHES_SHA256:=' + patches, mk)

    def test_local_tarball_when_present(self):
        if not TARBALL.is_file():
            self.skipTest('dl tarball not present in this checkout')
        digest = hashlib.sha256(TARBALL.read_bytes()).hexdigest()
        self.assertEqual(digest, self.hash)
        self.assertEqual(self.kernel['archive']['bytes'], TARBALL.stat().st_size)

    def test_no_external_git_kernel(self):
        for name in ('xg2010g.config', 'resolved.config'):
            text = (R / 'project/config' / name).read_text()
            # defconfig materialises empty-valued strings; only a non-empty
            # clone URI / ref would actually pull an external git kernel
            self.assertIsNone(re.search(r'^CONFIG_KERNEL_GIT_\w+="[^"]+"', text, re.M), name)
            self.assertIsNone(re.search(r'^# CONFIG_KERNEL_GIT_\w+ is not set', text, re.M), name)
        self.assertIsNone(re.search(r'^CONFIG_KERNEL_GIT_CLONE_URI=".+"$',
                                    (R / '.config').read_text(), re.M) if (R / '.config').exists() else None)

    def test_fork_submodule_kept_as_reference_only(self):
        row = next(s for s in self.lock['sources'] if s['name'] == 'airoha-kernel')
        self.assertFalse(row.get('build_input', True))
        self.assertEqual(row.get('role'), 'reference-only')


if __name__ == '__main__':
    unittest.main()
