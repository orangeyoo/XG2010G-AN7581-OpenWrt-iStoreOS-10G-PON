#!/usr/bin/env python3
"""Build synthetic FITs with mkimage; validate full payloads and safety DTBs."""
import gzip
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest

R = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('fitverify', R/'project/scripts/verify_images.py')
V = importlib.util.module_from_spec(spec)
spec.loader.exec_module(V)

class Fits(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        c.tmp = tempfile.TemporaryDirectory(prefix='xr-fit-contract-')
        c.addClassCleanup(c.tmp.cleanup)
        c.d = Path(c.tmp.name)
        c.dtbs = {}
        for role,name in [('normal','openubi'),('recovery','ram')]:
            source = R/f'target/linux/airoha/dts/an7581-gemtek-xg2010g-{name}-lab.dts'
            cpp = subprocess.run(['cpp','-nostdinc','-undef','-D__DTS__','-x','assembler-with-cpp',
                '-I',str(source.parent),'-I',str(R/'sources/airoha-kernel/include'),str(source)],capture_output=True,check=True)
            dtb = c.d/(role+'.dtb')
            subprocess.run(['dtc','-q','-I','dts','-O','dtb','-o',str(dtb),'-'],input=cpp.stdout,check=True)
            c.dtbs[role] = dtb
        kernel=bytearray(4096);kernel[56:60]=bytes.fromhex('41524d64')
        (c.d/'kernel.gz').write_bytes(gzip.compress(kernel,mtime=0))
        (c.d/'fs.bin').write_bytes(b'hsqs'+bytes(4092))
        (c.d/'ram.bin').write_bytes(b'070701'+bytes(4090))

    def makefit(self,role):
        dtb=self.dtbs[role]
        kind='filesystem' if role=='normal' else 'ramdisk'
        blob='fs.bin' if role=='normal' else 'ram.bin'
        link='loadables' if role=='normal' else 'ramdisk'
        its=self.d/(role+'.its'); fit=self.d/(role+'.itb')
        its.write_text('/dts-v1/; / { description="XG2010G synthetic contract test"; #address-cells=<1>; images {' +
            ' k {data=/incbin/("kernel.gz");type="kernel";arch="arm64";os="linux";compression="gzip";load=<0x80200000>;entry=<0x80200000>;hash{algo="sha256";};};' +
            f' d {{data=/incbin/("{dtb.name}");type="flat_dt";compression="none";arch="arm64";hash{{algo="sha256";}};}};' +
            f' r {{data=/incbin/("{blob}");type="{kind}";compression="none";arch="arm64";hash{{algo="sha256";}};}};' +
            f'}}; configurations {{default="c";c {{kernel="k";fdt="d";{link}="r";}};}};}};')
        cmd=[str(R/'staging_dir/host/bin/mkimage')]
        if role=='normal':cmd+=['-E','-B','0x1000','-p','0x1000']
        subprocess.run(cmd+['-f',str(its),str(fit)],cwd=self.d,check=True,stdout=subprocess.DEVNULL)
        return fit

    def test_normal_external_rootfs_and_readonly_dtb(self):
        p=self.makefit('normal')
        info,parts=V.check_fit(p,'normal','gemtek,xg2010g-openubi-lab')
        self.assertEqual(info['components_checked'],3)
        self.assertEqual(parts['filesystem']['offset']%4096,0)
        data=bytearray(p.read_bytes());data[parts['filesystem']['offset']+10]^=1;p.write_bytes(data)
        with self.assertRaisesRegex(ValueError,'mismatch'):V.check_fit(p,'normal','gemtek,xg2010g-openubi-lab')

    def test_recovery_embedded_initrd_nand_disabled(self):
        p=self.makefit('recovery');info,_=V.check_fit(p,'recovery','gemtek,xg2010g-ram-lab')
        self.assertEqual(info['components_checked'],3)
        with self.assertRaises(ValueError):V.check_fit(p,'normal','gemtek,xg2010g-ram-lab')

    def test_no_stock_or_recovery_mixup(self):
        p=self.makefit('normal')
        with self.assertRaises(ValueError):V.check_fit(p,'recovery','gemtek,xg2010g-openubi-lab')
        dtb=bytearray(self.dtbs['normal'].read_bytes())
        a=V.fdt(dtb);self.assertEqual(a[V.NAND+'/partitions/partition@20000']['reg'],bytes.fromhex('000200001ffe0000'))
        self.assertIn('read-only',a[V.NAND+'/partitions/partition@20000'])

    def test_recipe_selects_separate_recovery_dtb(self):
        source=(R/'target/linux/airoha/image/an7581.mk').read_text().split('define Device/gemtek_xg2010g-openubi-lab',1)[1].split('endef',1)[0]
        for token in ['IMAGES := sysupgrade.itb','KERNEL_IN_UBI := 1','FIT_HASH_ALGO := sha256','image-an7581-gemtek-xg2010g-ram-lab.dtb with-initrd','external-static-with-rootfs','fitblk']:
            self.assertIn(token,source)
        self.assertIn('an7581-gemtek-xg2010g-ram-lab',(R/'target/linux/airoha/image/an7581.mk').read_text())

if __name__=='__main__':unittest.main(verbosity=2)
