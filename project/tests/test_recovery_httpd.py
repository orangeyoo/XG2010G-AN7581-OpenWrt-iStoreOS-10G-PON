#!/usr/bin/env python3
"""Offline host tests for the recovery HTTP application layer.

Compiles the production project/recovery/integration/httpd.c together with
the physical window/adapter core against the host mocks and drives it via
its real lwIP-facing entry points. REAL-C EXTRACTION ONLY: this is not a
full lwIP/TCP integration test. No hardware, no make, no device."""
import os
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RUNNER = ROOT / 'project' / 'tests' / 'recovery-httpd' / 'run-http.sh'
# The suite reuses the real U-Boot JSON parser headers from a reference tree;
# run-http.sh resolves the same path.
REFINC = Path(os.environ.get('UBOOT_REF_INC') or ROOT.parent / 'uboot-an758x-pbs05' / 'include')

@unittest.skipUnless((REFINC / 'net' / 'httpd-json.h').is_file(),
                     'U-Boot reference headers not found; point UBOOT_REF_INC '
                     'at an include/ tree of pbs05/uboot-an758x to run this suite')
class RecoveryHttpdHostTests(unittest.TestCase):
    def test_c_suite(self):
        result = subprocess.run(['bash', str(RUNNER)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0,
                         'httpd host suite failed:\n' + result.stdout +
                         result.stderr)
        self.assertIn('httpd:', result.stdout)
        self.assertIn('ALL PASS', result.stdout)

if __name__ == '__main__':
    unittest.main()
