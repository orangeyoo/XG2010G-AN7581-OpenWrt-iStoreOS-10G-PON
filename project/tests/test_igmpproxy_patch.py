import hashlib
import json
import re
import shutil
import subprocess
import tarfile
import tempfile
import unittest
from pathlib import Path

R = Path(__file__).resolve().parents[2]

FEED_PKG = R / 'sources/feeds/packages/net/igmpproxy'
PATCH = FEED_PKG / 'patches/001-rttable-fix-use-after-free-on-route-aging.patch'
MAKEFILE = FEED_PKG / 'Makefile'
TARBALL = R / 'dl/igmpproxy-0.4.tar.gz'


def run(args, cwd=None):
    return subprocess.run(args, cwd=cwd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True)


class IgmpproxyPatchTest(unittest.TestCase):
    """igmpproxy 0.4 crashes with SIGSEGV (procd exit code 139, restart
    loop every ~14 s) whenever an active route is aged out while the LAN
    side has no IGMP subscriber - the real IPTV scenario of a set-top box
    powered off while the upstream keeps sending multicast.

    Root cause (device evidence wiro-20261117/iptv3-05-igmp.log): the
    kernel MFC upcall activates the route with OutVifs 0x00000000, so no
    MFC is installed and the later MRT_DEL_MFC ENOENT warning is benign;
    internAgeRoute() -> removeRoute() then frees the entry and falls
    through to BIT_ZERO(croute->ageVifBits) at rttable.c:713, a write
    into freed memory.  Verified with an AddressSanitizer build on the
    build host: unpatched reports heap-use-after-free at rttable.c:713,
    patched survives.

    The fix is a local downstream patch (upstream pali/igmpproxy master
    eb0aec2a508e still has the defect) carried inside the pinned feeds
    submodule.  These tests keep it from silently disappearing."""

    def test_patch_present_and_packaged(self):
        self.assertTrue(PATCH.is_file(), PATCH)
        self.assertGreater(PATCH.stat().st_size, 1024)
        makefile = MAKEFILE.read_text()
        self.assertIn('PKG_VERSION:=0.4', makefile)
        # the release bump distinguishes the fixed binary on the device
        self.assertIn('PKG_RELEASE:=3', makefile)

    def test_patch_documents_the_crash(self):
        text = PATCH.read_text()
        for needle in ('use-after-free', 'rttable.c:713', 'wiro-20261117',
                       'removeRoute', 'MRT_DEL_MFC', 'SIGSEGV'):
            self.assertIn(needle, text, needle)

    def test_feed_commit_pinned_in_source_lock(self):
        # sources.py check() verifies feed HEAD == lock in detail; repeat
        # the essential tie here so a direct unittest run also catches a
        # rebased feed that dropped the local igmpproxy commit.
        lock = json.loads((R / 'project/source-lock.json').read_text())
        row = next(s for s in lock['sources'] if s['name'] == 'feeds/packages')
        head = run(['git', '-C', str(FEED_PKG), 'rev-parse', 'HEAD']).stdout.strip()
        self.assertEqual(head, row['commit'])
        commit = run(['git', '-C', str(FEED_PKG), 'log', '-1',
                      '--format=%s', 'HEAD']).stdout.strip()
        self.assertIn('igmpproxy', commit)

    def test_patch_applies_to_pristine_upstream_tarball(self):
        if not TARBALL.is_file():
            self.skipTest('igmpproxy-0.4.tar.gz not present in this checkout')
        if not shutil.which('patch'):
            self.skipTest('patch(1) not available')

        # the dl cache must still be the exact upstream 0.4 the Makefile pins
        makefile = MAKEFILE.read_text()
        want = re.search(r'^PKG_HASH:=(\S+)', makefile, re.M).group(1)
        self.assertEqual(hashlib.sha256(TARBALL.read_bytes()).hexdigest(), want)

        with tempfile.TemporaryDirectory() as tmp:
            with tarfile.open(TARBALL) as tar:
                tar.extractall(tmp)
            src = Path(tmp) / 'igmpproxy-0.4'

            pristine = (src / 'src/rttable.c').read_text()
            self.assertIn('BIT_ZERO(croute->ageVifBits);', pristine)
            # the defect itself must be present upstream: after the
            # removeRoute() branch falls through to result = 1 without
            # returning, the trailing BIT_ZERO reads the freed entry
            self.assertRegex(pristine,
                             r'removeRoute\(croute\);[\s\S]{0,200}?result = 1;')

            for step in ('--dry-run', None):
                args = ['patch', '-p1']
                if step:
                    args.append(step)
                args += ['-i', str(PATCH)]
                result = run(args, cwd=src)
                self.assertEqual(result.returncode, 0,
                                 (step, result.stdout))

            fixed = (src / 'src/rttable.c').read_text()
            self.assertIn('removeRoute(croute);', fixed)
            # the removal branch must leave internAgeRoute() before the
            # trailing BIT_ZERO touches the freed entry again
            removal = re.search(
                r'removeRoute\(croute\);(?P<body>.*?)BIT_ZERO\(croute->ageVifBits\);',
                fixed, re.S)
            self.assertIsNotNone(removal, 'fix shape changed')
            self.assertIn('return 1;', removal.group('body'))
