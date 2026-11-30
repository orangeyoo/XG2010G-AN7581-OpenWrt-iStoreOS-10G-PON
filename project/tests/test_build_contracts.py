#!/usr/bin/env python3
"""Local source and packaging contracts; never contact a device."""
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

class BuildContracts(unittest.TestCase):
    def test_kernel_lock(self):
        data = json.loads((ROOT / 'project/source-lock.json').read_text())
        kernel = data['kernel']
        self.assertEqual(data['schema'], 2)
        self.assertEqual(kernel['version'], '6.18.53')
        self.assertRegex(kernel['archive']['sha256'], r'^[0-9a-f]{64}$')
        mk = (ROOT / 'project/source-lock.mk').read_text()
        self.assertIn('XG2010G_KERNEL_VERSION:=6.18.53', mk)
        self.assertIn('XG2010G_KERNEL_HASH:=' + kernel['archive']['sha256'], mk)
        self.assertIn('XG2010G_KERNEL_PATCHES_SHA256:=', mk)
        # the build itself must refuse a drifted tarball digest
        kernmk = (ROOT / 'include/kernel.mk').read_text()
        self.assertIn('XG2010G_KERNEL_HASH', kernmk)
        self.assertIn('$(error airoha kernel tarball hash does not match project/source-lock.mk)', kernmk)
        self.assertNotIn('XG2010G_KERNEL_PACKAGE_VERSION', mk)
        self.assertIn('$(LINUX_PKG_VERSION)', (ROOT / 'package/kernel/linux/Makefile').read_text())

    def test_apk_accepts_kernel_package_versions(self):
        # apk is a host package here, not a host tool: tools/compile does not build it.
        kernel = json.loads((ROOT / 'project/source-lock.json').read_text())['kernel']
        apk = ROOT / 'staging_dir/host/bin/apk'
        if not apk.exists():
            self.fail('host apk is required; build it with: '
                      'make package/system/apk/host/compile')
        for suffix in ['-r6', '.1.3.2-r1', '~9457919e2272edba82cd736437604a3e-r1']:
            subprocess.run([str(apk), 'version', '--check', kernel['version'] + suffix], check=True)

    def test_resolved_config_and_private_cache(self):
        config = ROOT / 'project/config/resolved.config'
        self.assertEqual(hashlib.sha256(config.read_bytes()).hexdigest(),
                         (ROOT / 'project/config/resolved.sha256').read_text().strip())
        tracked = subprocess.check_output(['git', '-C', str(ROOT), 'ls-files', '.config'], text=True)
        self.assertEqual(tracked, '')
        for directory in ['build_dir', 'staging_dir', 'dl']:
            path = ROOT / directory
            self.assertFalse(path.is_symlink(), directory)
            self.assertTrue(path.resolve().is_relative_to(ROOT), directory)

    def test_fit_parser_rejects_non_fdt(self):
        path = ROOT / 'project/scripts/verify_images.py'
        spec = importlib.util.spec_from_file_location('xr_image_verify', path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with self.assertRaises(ValueError): module.fdt(b'not a firmware')
        with self.assertRaises(ValueError): module.fdt(bytes.fromhex('d00dfeed') + bytes(36))

if __name__ == '__main__':
    unittest.main(verbosity=2)
