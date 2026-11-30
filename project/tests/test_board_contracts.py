#!/usr/bin/env python3
"""Offline only: python3 -I project/tests/test_board_contracts.py.
Uses cpp/dtc/fdtget/sh; no make, devices or source-tree test outputs.
Kernel-side board contracts for the Wiro iStore profile on the
6.18.53+committed-patches kernel (XR1710G-validated inputs).
"""
from pathlib import Path
import re, shutil, subprocess, tempfile, unittest
R = Path(__file__).resolve().parents[2]
T = R / 'target/linux/airoha'
K = R / 'sources/airoha-kernel'  # pinned reference submodule (include/ only)
PREPARED = R / 'build_dir/target-aarch64_cortex-a53_musl/linux-airoha_an7581/linux-6.18.53'
E = '/soc/ethernet@1fb50000'
S = '/soc/switch@1fb58000'
def run(args, **kw):
    return subprocess.run([str(x) for x in args], text=True, capture_output=True, **kw)
class Contracts(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        for tool in ('cpp', 'dtc', 'fdtget', 'sh'):
            if not shutil.which(tool): raise RuntimeError('Missing tool: ' + tool)
        c.tmp = tempfile.TemporaryDirectory(prefix='xg2010g-contract-')
        c.addClassCleanup(c.tmp.cleanup); c.dtb = Path(c.tmp.name) / 'board.dtb'
        pp = run(['cpp','-nostdinc','-undef','-D__DTS__','-x','assembler-with-cpp',
            '-I',T/'dts','-I',K/'include',T/'dts/an7581-gemtek-xg2010g-wiro.dts'])
        if pp.returncode: raise RuntimeError(pp.stderr)
        dt = run(['dtc','-I','dts','-O','dtb','-o',c.dtb,'-'],input=pp.stdout)
        if dt.returncode: raise RuntimeError(dt.stderr)
        print('DT compiled; nonfatal warnings:',dt.stderr.count('Warning ('),flush=True)
    def prop(self,n,k,t='s'):
        p=run(['fdtget','-t',t,self.dtb,n,k])
        return p.stdout.strip() if p.returncode==0 else None
    def has(self,n,k):
        return run(['fdtget','-t','s',self.dtb,n,k]).returncode==0
    def test_kernel_inputs_present(self):
        # The firmware kernel = upstream 6.18.53 tarball + these committed sets.
        for d,n in [('generic/backport-6.18',100),('generic/hack-6.18',50),
                    ('generic/pending-6.18',150),('airoha/patches-6.18',150)]:
            files=[p for p in (R/'target/linux'/d).rglob('*.patch')]
            self.assertGreater(len(files),n,d)
        self.assertTrue((R/'target/linux/generic/pending-6.18/742-net-phy-realtek-add-5G-and-10G-PHY-support.patch').is_file())
        for p in ['310-09-net-pcs-airoha-add-PCS-driver-for-Airoha-AN7581-SoC.patch',
                  '310-06-net-airoha-add-initial-fixup-for-GDM3-4-port-support.patch',
                  '165-02-v7.2-net-airoha-Support-multiple-net_devices-for-a-single.patch',
                  '921-net-airoha-npu-fix-firmware-loading-issue.patch',
                  '922-net-airoha-classify-external-lan-ports-from-DT.patch']:
            self.assertTrue((T/'patches-6.18'/p).is_file(),p)
        v=(R/'target/linux/generic/kernel-6.18').read_text()
        self.assertIn('LINUX_VERSION-6.18 = .53',v)
        self.assertIsNotNone(re.search(r'^LINUX_KERNEL_HASH-6\.18\.53 = [0-9a-f]{64}$', v, re.M), 'kernel hash line')
    def test_subtarget_config_symbols(self):
        cfg=(T/'an7581/config-6.18').read_text()
        for sym in ['CONFIG_NET_AIROHA=y','CONFIG_NET_AIROHA_NPU=y',
                    'CONFIG_NET_DSA_MT7530_MMIO=y','CONFIG_NET_DSA_TAG_MTK=y',
                    'CONFIG_PCS_AIROHA_AN7581=y','CONFIG_AIR_EN8811H_PHY=m',
                    'CONFIG_MTD_UBI_BLOCK=y','CONFIG_XFRM=y','CONFIG_XFRM_OFFLOAD=y']:
            self.assertIn(sym,cfg,sym)
        # fork-only symbols must not linger in the kernel config
        for stale in ['CONFIG_AIROHA_EN8811H_PHY','CONFIG_PCS_AIROHA_COMMON',
                      'CONFIG_NET_AIROHA_TSO']:
            self.assertNotIn(stale,cfg,stale)
        # PON runs on out-of-tree airoha-pon modules; the old in-tree xPON
        # subsystem and the runtime overlay support are gone.
        for stale in ['CONFIG_XPON','CONFIG_AIROHA_XPON','CONFIG_PHY_AIROHA_XPON',
                      'CONFIG_OPTICAL_FRONTEND','CONFIG_AIROHA_LDDLA_PHY','CONFIG_OF_CONFIGFS']:
            self.assertNotIn(stale,cfg,stale)
    def test_en8811h_module_contract(self):
        s=(R/'package/kernel/linux/modules/netdevices.mk').read_text().split('define KernelPackage/phy-airoha-en8811h',1)[1].split('endef',1)[0]
        for x in ['CONFIG_AIR_EN8811H_PHY','drivers/net/phy/air_en8811h.ko',
                  'AutoLoad,18,air_en8811h,1','+airoha-en8811h-firmware']: self.assertIn(x,s)
        self.assertNotIn('CONFIG_AIROHA_EN8811H_PHY',s)
        fw=(R/'package/firmware/linux-firmware/airoha.mk').read_text()
        for x in ['airoha/EthMD32.dm.bin','airoha/EthMD32.DSP.bin',
                  'airoha/en7581_npu_rv32.bin','airoha/en7581_npu_data.bin']:
            self.assertIn(x,fw,x)
        # the wiro profile ships the basic NPU firmware and excludes Wi-Fi variants
        recipe=(T/'image/an7581.mk').read_text().split('define Device/gemtek_xg2010g-wiro',1)[1].split('endef',1)[0]
        self.assertIn('-airoha-en7581-mt7996-npu-firmware',recipe)
        self.assertIn('rtl826x-firmware',recipe)
        self.assertIn('kmod-phy-realtek',recipe)
        self.assertIn('airoha-en7581-npu-firmware',(T/'an7581/target.mk').read_text())
    def test_npu_defaults(self):
        n='/soc/npu@1e900000'
        self.assertEqual(self.prop(n,'status'),'okay')
        # 1710 kernel npu driver: no fork interrupt-names/scu plumbing and
        # no firmware-name override (default = non-WiFi basic firmware).
        self.assertIsNone(self.prop(n,'interrupt-names'))
        self.assertIsNone(self.prop(n,'airoha,scu'))
        self.assertIsNone(self.prop(n,'firmware-name'))
    def test_optical_and_voice_disabled(self):
        # PON nodes follow the XG2010G binding (airoha-xpon/en7572); voice stays off.
        X='/soc/ethernet@1fb64000'
        for n,comp,status in [(X,'airoha,an7581-xpon-mac','okay'),
                              ('/pcm-spi@1fbc0000','wiro,xg2010g-pcm-spi-reserved','disabled')]:
            self.assertEqual(self.prop(n,'status'),status,n)
            self.assertEqual(self.prop(n,'compatible'),comp,n)
        self.assertIsNone(self.prop('/phy@1faf0000','compatible'))
        self.assertIsNone(self.prop('/xmac@1fb60000','compatible'))
        F='/soc/i2c0@1fbf8000/optical-front-end@50'
        self.assertIsNone(self.prop(F,'status'))
        self.assertEqual(self.prop(F,'compatible'),'airoha,en7572')
        self.assertEqual(self.prop(X,'optical-front-end','x'),self.prop(F,'phandle','x'))
        self.assertEqual(self.prop(X,'data-path','x'),self.prop(E+'/ethernet@2','phandle','x'))
        for n in ['/soc/afe@1fbe2200','/sound']:
            self.assertEqual(self.prop(n,'status'),'disabled',n)
        # gdm2 is the pon0 data path of the xPON MAC; pon_pcs owns the SerDes
        self.assertEqual(self.prop(E+'/ethernet@2','status'),'okay')
        self.assertIsNone(self.prop(E+'/ethernet@2','pcs-handle'))
        self.assertTrue(self.has(E+'/ethernet@2','airoha,pon-data-path'))
        self.assertEqual(self.prop('/soc/pcs@1fa08000','status'),'okay')
    def test_phy_wiring_matches_1710_binding(self):
        for reg,gpiohex in (('5','1d'),('8','1b')):
            n=S+'/mdio/ethernet-phy@'+reg
            self.assertEqual(self.prop(n,'compatible'),'ethernet-phy-ieee802.3-c45')
            self.assertEqual(self.prop(n,'reset-gpios','x').split()[1],gpiohex)
            self.assertEqual(self.prop(n,'reset-assert-us','u'),'200000')
            self.assertEqual(self.prop(n,'reset-deassert-us','u'),'200000')
            # fork-only property must be gone; 1710 phylib drives reset timing
            self.assertFalse(self.has(n,'reset-before-id-read'))
            self.assertEqual(self.prop(n,'tx-polarity','u'),'1')  # PHY_POL_INVERT
            self.assertEqual(self.prop(n,'rx-polarity','u'),'1')
        en=S+'/mdio/ethernet-phy@f'
        self.assertEqual(self.prop(en,'compatible'),'ethernet-phy-id03a2.a411')
        self.assertEqual(self.prop(en,'reset-assert-us','u'),'1000000')
        self.assertEqual(self.prop(en,'reset-deassert-us','u'),'100000')
        # internal switch PHY: no invented interrupt wiring (1710 style polls)
        self.assertIsNone(self.prop(S+'/mdio/ethernet-phy@c','interrupts'))
    def test_nbq_pcs_wiring(self):
        cases=[('4/ethernet-port@0','0','/soc/pcs@1fa09000',[]),
               ('4/ethernet-port@1','1','/soc/pcs@1fa07000',[]),
               ('3/ethernet-port@5','5','/soc/pcs@1fa04000',['1'])]
        for suffix,nbq,pcs,lane in cases:
            n=E+'/ethernet@'+suffix
            self.assertEqual(self.prop(n,'reg','x'),nbq)
            self.assertEqual(self.prop(n,'pcs-handle','x').split(),[self.prop(pcs,'phandle','x')]+lane)
            self.assertTrue(self.has(n,'airoha,lan-port'),n)
        self.assertEqual(self.prop(E+'/ethernet@3','compatible'),'airoha,eth-mac')
        for pcs in ['/soc/pcs@1fa09000','/soc/pcs@1fa07000','/soc/pcs@1fa04000']:
            self.assertEqual(self.prop(pcs,'status'),'okay',pcs)
        self.assertEqual(self.prop('/soc/pcs@1fa08000','status'),'okay')  # PON PCS, xPON-owned
        self.assertEqual(self.prop(E+'/ethernet@4','compatible'),'airoha,eth-mac')
        self.assertIsNone(self.prop(E+'/ethernet@4','pcs-handle'))  # per-port handles
    def test_i2c_usb_fxs(self):
        for n in ['/soc/i2c0@1fbf8000','/soc/i2c1@1fbf8100']:
            self.assertEqual(self.prop(n,'compatible'),'mediatek,mt7621-i2c',n)
            self.assertEqual(self.prop(n,'status'),'okay',n)
        for n in ['/soc/usb@1fab0000','/soc/usb@1fad0000','/soc/phy@1fae0000',
                  '/soc/mmc@1fa0e000','/soc/pcie@1fc00000','/soc/pcie@1fc20000',
                  '/soc/pcie@1fc40000','/soc/phy@1fa5a000']:
            self.assertEqual(self.prop(n,'status'),'disabled',n)
        # lan3 PCS uses the USB0 SERDES PHY independently of disabled hosts.
        self.assertEqual(self.prop('/soc/phy@1fac0000','status'),'okay')
    def test_netdev_names_unique(self):
        dt=run(['dtc','-I','dtb','-O','dts',self.dtb])
        self.assertEqual(dt.returncode,0,dt.stderr)
        names=[]
        for l in dt.stdout.splitlines():
            if 'openwrt,netdev-name =' in l:
                names.append(l.split(chr(34))[1])
        # pon0 is named by airoha_eth ("pon%d") for the airoha,pon-data-path GDM.
        self.assertEqual(sorted(names),['lan1','lan2','lan3'])
    def test_cpufreq_binding_from_dtsi(self):
        # 1710 dtsi supplies chip-scu+mcucfg windows; the board adds nothing.
        self.assertEqual(self.prop('/cpufreq','compatible'),'airoha,en7581-cpufreq')
        self.assertEqual(self.prop('/cpufreq','reg-names'),'chip-scu mcucfg')
        self.assertEqual(run(['fdtget','-t','x',self.dtb,'/cpufreq','reg']).stdout.split(),
                         ['0','1fa20000','0','2c0','0','1efbe000','0','800'])
    @unittest.skipUnless(PREPARED.is_dir() and (PREPARED/'.config').is_file(),
                         'prepared kernel tree absent (authoritative check runs in build.py)')
    def test_prepared_kernel_symbols(self):
        cfg=(PREPARED/'.config').read_text()
        for sym in ['CONFIG_NET_AIROHA=y','CONFIG_NET_AIROHA_NPU=y','CONFIG_NET_DSA_MT7530_MMIO=y',
                    'CONFIG_PCS_AIROHA_AN7581=y','CONFIG_REALTEK_PHY=m','CONFIG_AIR_EN8811H_PHY=m',
                    'CONFIG_BRIDGE=y','CONFIG_VLAN_8021Q=y','CONFIG_IP_MROUTE=y','CONFIG_IPV6_MROUTE=y',
                    'CONFIG_MTD_UBI_BLOCK=y','CONFIG_SPI_AIROHA_SNFI=y']:
            self.assertIn(sym,cfg,sym)
if __name__=='__main__': unittest.main(verbosity=2)
