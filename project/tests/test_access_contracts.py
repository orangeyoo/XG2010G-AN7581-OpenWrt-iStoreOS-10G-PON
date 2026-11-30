#!/usr/bin/env python3
"""Offline access contracts; run with python3 -I. No hardware or make."""
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]
ACCESS = ROOT / 'package/utils/airoha/luci-app-xg2010g-access'

class Contracts(unittest.TestCase):
    def test_javascript(self):
        for file in sorted((ACCESS/'htdocs').rglob('*.js')):
            subprocess.run(['node','--check',str(file)], check=True)

    def test_legacy_pon_app_inert(self):
        old=ROOT/'package/luci-app-xg2010g-pon/root'
        self.assertEqual(json.loads((old/'usr/share/luci/menu.d/luci-app-xg2010g-pon.json').read_text()),{})
        self.assertEqual(json.loads((old/'usr/share/rpcd/acl.d/luci-app-xg2010g-pon.json').read_text()),{})
        self.assertNotIn('lsmod',(old/'usr/libexec/xg2010g-pon-status').read_text())

    def test_access_permission_and_path_contract(self):
        acl=json.loads((ACCESS/"root/usr/share/rpcd/acl.d/luci-app-xg2010g-access.json").read_text())
        for group in acl.values():
            for mode in ["read","write"]:
                self.assertNotIn("uci",group.get(mode,{}))
                self.assertNotIn("file",group.get(mode,{}))
        self.assertEqual(acl["luci-app-xg2010g-access-status"]["read"]["ubus"]["xg2010g.access"],["status"])
        self.assertEqual(set(acl["luci-app-xg2010g-access"]["write"]["ubus"]["xg2010g.access"]),{"save","rollback"})
        controller=(ACCESS/"root/usr/share/rpcd/ucode/xg2010g.access").read_text()
        self.assertNotIn("system(",controller)
        self.assertNotIn("popen(",controller)
        self.assertNotIn("request.args.path",controller)
        self.assertNotIn("request.args.command",controller)
        self.assertIn("pending_reboot:true",controller)
        self.assertIn("cursor('/etc/config',STAGE,'')",controller)
        recovery=(ACCESS/"root/etc/init.d/xg2010g-access-recover").read_text()
        self.assertIn("START=19",recovery)
        subprocess.run(["sh","-n",str(ACCESS/"root/etc/init.d/xg2010g-access-recover")],check=True)

    def test_access_ucode(self):
        ucode=ROOT/"staging_dir/hostpkg/bin/ucode"
        if not ucode.exists(): self.skipTest("Host ucode absent; run package tests when available")
        subprocess.run(["python3","-I",str(ACCESS/"tests/run.py"),"--ucode",str(ucode)],check=True)

if __name__ == '__main__':
    unittest.main(verbosity=2)
