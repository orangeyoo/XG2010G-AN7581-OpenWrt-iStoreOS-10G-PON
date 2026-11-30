#!/usr/bin/env python3
"""Offline host tests for the recovery physical window/adapter session core.
Compiles project/recovery/integration/{physical_window,xr_restore_adapter}.c
against the recovery-physical mock and runs the C suites. No hardware, no
make, no device. Run with python3 -I."""
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RUNNER = ROOT / 'project' / 'tests' / 'recovery-physical' / 'run.sh'

class RecoveryPhysicalHostTests(unittest.TestCase):
    def test_c_suites(self):
        result = subprocess.run(['bash', str(RUNNER)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0,
                         'host suites failed:\n' + result.stdout + result.stderr)
        self.assertIn('ALL PASS', result.stdout)
        self.assertIn('pw_core:', result.stdout)
        self.assertIn('adapter:', result.stdout)

if __name__ == '__main__':
    unittest.main()
