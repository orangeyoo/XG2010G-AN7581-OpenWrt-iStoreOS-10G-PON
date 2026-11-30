#!/usr/bin/env python3
"""Wiro iStore (gemtek_xg2010g-wiro) source contracts; offline only.

python3 -I project/tests/test_wiro_contracts.py
Covers the self-authored Wiro board files: DTS identity/layout/ports/LEDs
from on-device hardware validation (2026-11-17), image recipe, sysupgrade
gate wiring, board.d defaults, branding config and feed metadata.
"""
from pathlib import Path
import json
import shutil
import subprocess
import tempfile
import unittest

R = Path(__file__).resolve().parents[2]
T = R / 'target/linux/airoha'
K = R / 'sources/airoha-kernel'
E = '/soc/ethernet@1fb50000'
S = '/soc/switch@1fb58000'
NAND = '/soc/spi@1fa10000/nand@0'
UBI = NAND + '/partitions/partition@20000'

def run(args, **kw):
    return subprocess.run([str(x) for x in args], text=True, capture_output=True, **kw)

class WiroContracts(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        for tool in ('cpp', 'dtc', 'fdtget', 'sh'):
            if not shutil.which(tool): raise RuntimeError('Missing tool: ' + tool)
        c.tmp = tempfile.TemporaryDirectory(prefix='wiro-contract-')
        c.addClassCleanup(c.tmp.cleanup); c.dtb = Path(c.tmp.name) / 'wiro.dtb'
        pp = run(['cpp','-nostdinc','-undef','-D__DTS__','-x','assembler-with-cpp',
            '-I',T/'dts','-I',K/'include',T/'dts/an7581-gemtek-xg2010g-wiro.dts'])
        if pp.returncode: raise RuntimeError(pp.stderr)
        dt = run(['dtc','-I','dts','-O','dtb','-o',c.dtb,'-'],input=pp.stdout)
        if dt.returncode: raise RuntimeError(dt.stderr)
        c.recipe = (T/'image/an7581.mk').read_text().split('define Device/gemtek_xg2010g-wiro',1)[1].split('endef',1)[0]

    def prop(self,n,k,t='s'):
        p=run(['fdtget','-t',t,self.dtb,n,k])
        return p.stdout.strip() if (p.returncode==0 and p.stdout.strip()) else None
    def has(self,n,k):
        return run(['fdtget','-t','s',self.dtb,n,k]).returncode==0

    def test_identity_and_bootargs(self):
        self.assertEqual(self.prop('/','compatible'),'wiro,xg2010g airoha,an7581 airoha,en7581')
        self.assertNotIn('gemtek',self.prop('/','compatible'))
        self.assertEqual(self.prop('/','model'),'Gemtek XG2010G (Wiro iStore)')
        self.assertEqual(self.prop('/chosen','bootargs'),'console=ttyS0,115200 earlycon')
        self.assertEqual(self.prop('/chosen','bootargs-append').strip(),'ubi.fm_autoconvert=1')
        self.assertNotIn('root=',self.prop('/chosen','bootargs'))
        self.assertEqual(run(['fdtget','-t','x',self.dtb,'/memory@80000000','reg']).stdout.split(),['0','80000000','0','40000000'])

    def test_flash_layout(self):
        self.assertEqual(self.prop(NAND+'/partitions/partition@0','label'),'bl2')
        self.assertEqual(run(['fdtget','-t','x',self.dtb,NAND+'/partitions/partition@0','reg']).stdout.split(),['0','20000'])
        self.assertTrue(self.has(NAND+'/partitions/partition@0','read-only'))  # boolean
        self.assertEqual(self.prop(UBI,'label'),'ubi')
        self.assertEqual(run(['fdtget','-t','x',self.dtb,UBI,'reg']).stdout.split(),['20000','1ffe0000'])
        self.assertEqual(self.prop(UBI,'compatible'),'linux,ubi')
        # ubi container must be writable: sysupgrade writes volumes in place
        self.assertFalse(self.has(UBI,'read-only'))  # boolean absent
        volnodes=run(['fdtget','-l',self.dtb,UBI+'/volumes']).stdout.split()
        names={self.prop(UBI+'/volumes/'+v,'volname') for v in volnodes}
        self.assertEqual(names,{'fip','ubootenv','ubootenv2','factory','fit'})
        for v in ('ubi-volume-ubootenv','ubi-volume-ubootenv2'):
            self.assertEqual(self.prop(UBI+'/volumes/'+v+'/nvmem-layout','compatible'),'u-boot,env-redundant-bool')
        self.assertEqual(run(['fdtget','-t','x',self.dtb,UBI+'/volumes/ubi-volume-factory/nvmem-layout/pon-serial@d2','reg']).stdout.split(),['d2','c'])
        for cell,reg in [('pon-mac@6c','6c 11'),('lan-mac@86','86 11'),('calibration@12000','12000 200')]:
            n=UBI+'/volumes/ubi-volume-factory/nvmem-layout/'+cell
            self.assertEqual(run(['fdtget','-t','x',self.dtb,n,'reg']).stdout.split(),reg.split())
            if 'mac' in cell:
                self.assertEqual(self.prop(n,'compatible'),'mac-base')
                self.assertEqual(self.prop(n,'#nvmem-cell-cells','u'),'1')
        # chosen/rootdisk must point at this UBI's fit volume
        fit_ph=self.prop(UBI+'/volumes/ubi-volume-fit','phandle','x')
        self.assertEqual(self.prop('/chosen','rootdisk','x'),fit_ph)
        # hardware-validated NAND configuration
        self.assertEqual(self.prop(NAND,'compatible'),'winbond,w25n04kv spi-nand')
        self.assertEqual(self.prop(NAND,'nand-ecc-engine','x'),self.prop(NAND,'phandle','x'))
        self.assertEqual(self.prop(NAND,'spi-max-frequency','u'),'50000000')

    def test_ports_and_macs(self):
        cases=[('ethernet@4/ethernet-port@0','lan1','0','/soc/pcs@1fa09000',[],'0','5'),
               ('ethernet@4/ethernet-port@1','lan3','1','/soc/pcs@1fa07000',[],'2','f'),
               ('ethernet@3/ethernet-port@5','lan2','5','/soc/pcs@1fa04000',['1'],'1','8')]
        for suffix,name,nbq,pcs,lane,macidx,phyreg in cases:
            n=E+'/'+suffix
            self.assertEqual(self.prop(n,'openwrt,netdev-name'),name)
            self.assertEqual(self.prop(n,'compatible'),'airoha,eth-port')
            self.assertEqual(self.prop(n,'pcs-handle','x').split(),[self.prop(pcs,'phandle','x')]+lane)
            self.assertEqual(self.prop(n,'status'),'okay')
            cells=self.prop(n,'nvmem-cells','x').split()
            self.assertEqual(len(cells),2,(n,cells))  # phandle + mac-base index
            self.assertEqual(cells[1],str(int(macidx)))
        # CPU conduit gdm1 takes mac index 3
        g1=E+'/ethernet@1'
        self.assertEqual(self.prop(g1,'status'),'okay')
        self.assertEqual(self.prop(g1,'nvmem-cells','x').split()[1],'3')
        self.assertEqual(self.prop(g1,'phy-mode'),'internal')
        # fourth copper jack enabled behind the GSW
        self.assertEqual(self.prop(S,'status'),'okay')
        self.assertEqual(self.prop(S+'/ports/port@4','status'),'okay')
        self.assertEqual(self.prop(S+'/ports/port@4','label'),'lan4')
        self.assertEqual(self.prop(S+'/mdio/ethernet-phy@c','status'),'okay')
        for i in (1,2,3):
            self.assertEqual(self.prop(S+'/ports/port@'+str(i),'status'),'disabled')
        # RTL8261N reset/polarity wiring (GPIO29=0x1d, GPIO27=0x1b)
        for reg,gpiohex in (('5','1d'),('8','1b')):
            n=S+'/mdio/ethernet-phy@'+reg
            self.assertEqual(self.prop(n,'reset-gpios','x').split()[1],gpiohex)
            self.assertEqual(self.prop(n,'reset-assert-us','u'),'200000')
            self.assertEqual(self.prop(n,'reset-deassert-us','u'),'200000')
            # 1710 kernel phylib has no reset-before-id-read; polarity is
            # expressed with PHY_POL_INVERT (=1)
            self.assertFalse(self.has(n,'reset-before-id-read'))
            self.assertEqual(self.prop(n,'tx-polarity','u'),'1')
            self.assertEqual(self.prop(n,'rx-polarity','u'),'1')
        en=S+'/mdio/ethernet-phy@f'
        self.assertEqual(self.prop(en,'compatible'),'ethernet-phy-id03a2.a411')
        self.assertEqual(self.prop(en,'reset-assert-us','u'),'1000000')
        self.assertEqual(self.prop(en,'reset-deassert-us','u'),'100000')

    def test_disabled_hardware(self):
        # PON (xpon_mac, pon_pcs, gdm2 data path, EN7572) is
        # enabled at boot - details in test_pon_contracts.py.
        # Unverified voice/USB/PCIe stay off.
        self.assertEqual(self.prop('/soc/ethernet@1fb64000','status'),'okay')
        for n in ['/pcm-spi@1fbc0000','/soc/afe@1fbe2200','/sound',
                  '/soc/usb@1fab0000','/soc/usb@1fad0000','/soc/phy@1fae0000',
                  '/soc/mmc@1fa0e000','/soc/pcie@1fc00000','/soc/pcie@1fc20000','/soc/pcie@1fc40000']:
            self.assertEqual(self.prop(n,'status'),'disabled',n)
        self.assertEqual(self.prop(E+'/ethernet@2','status'),'okay')
        self.assertEqual(self.prop('/soc/pcs@1fa08000','status'),'okay')
        # USB0 SERDES PHY stays on for the lan3 PCS lane
        self.assertEqual(self.prop('/soc/phy@1fac0000','status'),'okay')
        self.assertIsNone(self.prop(E+'/ethernet@2','pcs-handle'))
        self.assertEqual(self.prop('/soc/npu@1e900000','status'),'okay')
        self.assertIsNone(self.prop('/soc/npu@1e900000','firmware-name'))
        self.assertEqual(self.prop('/soc/ethernet@1fb50000','status'),'okay')

    def test_leds_keys_aliases(self):
        leds={l:self.prop('/leds/'+l,'gpios','x') for l in
              ('led-status-red','led-status-green','led-status-blue','led-status-white',
               'led-internet','led-pon','led-pon-los','led-lan4-green','led-lan4-yellow')}
        expect={'led-status-red':'2b','led-status-green':'2c','led-status-blue':'2d',
                'led-status-white':'21','led-internet':'e','led-pon':'f','led-pon-los':'10',
                'led-lan4-green':'2e','led-lan4-yellow':'2a'}
        for k,v in expect.items(): self.assertEqual(leds[k].split()[1],v,k)
        self.assertEqual(self.prop('/leds/led-lan4-green','function'),'lan')
        self.assertEqual(self.prop('/leds/led-lan4-green','function-enumerator','u'),'4')
        self.assertEqual(self.prop('/keys/key-reset','label'),'reset')
        self.assertIn('198',self.prop('/keys/key-reset','linux,code','x'))
        # aliases carry path-type properties; verify from the decompiled DT
        dts=run(['dtc','-I','dtb','-O','dts',self.dtb]).stdout
        for a,v in [('led-boot','/leds/led-status-red'),('led-failsafe','/leds/led-status-blue'),
                    ('led-running','/leds/led-status-green'),('led-upgrade','/leds/led-status-blue'),
                    ('label-mac-device',E+'/ethernet@4/ethernet-port@0')]:
            self.assertIn(a+' = "'+v+'"',dts,a)

    def test_recipe(self):
        for x in ['DEVICE_DTS := an7581-gemtek-xg2010g-wiro','DEVICE_COMPAT_VERSION := 1.0',
                  'BLOCKSIZE := 128k','PAGESIZE := 2048','UBOOTENV_IN_UBI := 1','KERNEL_IN_UBI := 1',
                  'KERNEL := kernel-bin | gzip',
                  'fit lzma $$(KDIR)/image-an7581-gemtek-xg2010g-wiro.dtb with-initrd | pad-to 128k',
                  'KERNEL_INITRAMFS_SUFFIX := -recovery.itb','IMAGES := sysupgrade.itb',
                  'fit gzip $$(KDIR)/image-an7581-gemtek-xg2010g-wiro.dtb external-static-with-rootfs',
                  'append-metadata','SUPPORTED_DEVICES := wiro,xg2010g',
                  'fitblk','wiro-brand','luci-theme-argon','luci-app-store','luci-app-istorex',
                  'luci-app-quickstart','quickstart','luci-app-argon-config',
                  '-kmod-mt7996e','-wpad-mbedtls','-wireless-regdb','-airoha-en7581-mt7996-npu-firmware',
                  'kmod-phy-airoha-en8811h','rtl826x-firmware']:
            self.assertIn(x,self.recipe,x)
        # mkits defaults: configuration "config-1" and sha1 hashes
        self.assertNotIn('FIT_HASH_ALGO',self.recipe)
        self.assertNotIn('DEVICE_DTS_CONFIG',self.recipe)
        # PON/IPTV ship the out-of-tree PON stack; details in test_pon_contracts.
        for x in ['kmod-airoha-xpon','kmod-airoha-en7572','airoha-ponctl','airoha-pond',
                  'luci-app-pon','luci-app-iptv','i2c-tools']:
            self.assertIn(x,self.recipe,x)
        for x in ['xpon-agent','luci-app-xpon','xpon-optical','luci-app-wiro-pon',
                  'luci-app-wiro-iptv','msd-lite','airoha-pon-firmware','airoha-pon-manager']:
            self.assertNotIn(x,self.recipe,x)
        self.assertIn('DEVICE_DTC_FLAGS := -@',self.recipe)

    def test_platform_gates(self):
        p=T/'an7581/base-files/lib/upgrade/platform.sh'
        text=p.read_text()
        self.assertEqual(run(['sh','-n',p]).returncode,0)
        for token in ['wiro_flash_layout_ok','wiro_boot_chain_ok','wiro_image_ok',
                      'wiro_space_ok','wiro_verify_written','fit_check_image',
                      'wiro_do_upgrade','nand_do_flash_file','avail_eraseblocks',
                      'reserved_ebs','fwtool','jsonfilter','WIRO_FACTORY_MAC_OFFSET',
                      'REQUIRE_IMAGE_METADATA=1']:
            self.assertIn(token,text,token)
        # the five pre-write gates run before the writer in do_upgrade
        self.assertIn('wiro_flash_layout_ok &&\n\t\twiro_boot_chain_ok &&',text)
        self.assertIn('wiro_space_ok "$1" &&\n\t\twiro_do_upgrade "$1"',text)
        # the readback must run before the configuration commit and reboot
        self.assertIn('if nand_do_flash_file "$1" && wiro_verify_written "$want_bytes" "$want_digest"; then',text)
        self.assertLess(text.index('want_digest="$(wiro_digest "$1")"'),text.index('nand_do_flash_file "$1"'))
        self.assertLess(text.index('wiro_verify_written "$want_bytes"'),text.index('nand_do_upgrade_success'))
        # tools the stage2 ramdisk needs for the readback are copied into it
        self.assertIn('sha256sum',text.split('RAMFS_COPY_BIN=',1)[1].split(chr(10),1)[0])
        self.assertNotIn('stat -c',text)
        # upstream fit_do_upgrade reboots before anything could verify; never call it
        self.assertNotIn('fit_do_upgrade "$1"',text)
        self.assertNotIn('exec /bin/sh',text)
        # bl2/fip/factory/env volumes must never be write targets
        self.assertNotIn('mtd write',text)
        # lab and foreign board names stay blocked
        for name in ['gemtek,xg2010g-openubi-lab','gemtek,xg2010g-ram-lab','gemtek,xg2010g-ubi','gemtek,xg2010g']:
            self.assertIn(name,text,name)
        # fit.sh ships from the fitblk package (upstream helpers)
        fit=(R/'package/utils/fitblk/files/fit.sh').read_text()
        for fn in ('fit_do_upgrade','fit_check_image','export_fitblk_bootdev'):
            self.assertIn(fn+'()',fit)

    def test_platform_behavioral(self):
        # On a host without /sys/class/mtd the layout gate must refuse both
        # entry points before any writer stub can run.
        import tempfile
        p=T/'an7581/base-files/lib/upgrade/platform.sh'
        with tempfile.TemporaryDirectory(prefix='wiro-up-contract-') as td:
            stub=Path(td)/'stub.sh'
            for entry in ['platform_check_image','platform_do_upgrade']:
                lines=["board_name() { printf '%s' 'wiro,xg2010g'; }",
                    "nand_find_ubi() { printf UNSAFE_WRITER; return 99; }",
                    "nand_find_volume() { printf UNSAFE_WRITER; return 99; }",
                    "mtd() { printf UNSAFE_WRITER; return 99; }",
                    "sync() { printf UNSAFE_WRITER; return 99; }",
                    "fwtool_check_image() { printf UNSAFE_WRITER; return 0; }",
                    "default_do_upgrade() { printf UNSAFE_WRITER; return 99; }",
                    "fit_check_image() { printf UNSAFE_WRITER; return 0; }",
                    "fit_do_upgrade() { printf UNSAFE_WRITER; return 0; }",
                    "fwtool() { printf UNSAFE_WRITER; return 0; }",
                    "jsonfilter() { printf UNSAFE_WRITER; return 0; }",
                    "strings() { printf UNSAFE_WRITER; return 0; }",
                    ". '"+str(p)+"'", entry+' /nonexistent/image']
                r=run(['sh','-c',chr(10).join(lines)])
                self.assertEqual(r.returncode,1,(entry,r.stdout,r.stderr))
                self.assertIn('Wiro sysupgrade refused',r.stderr)
                self.assertNotIn('UNSAFE_WRITER',r.stdout+r.stderr)

    def test_space_gate_counts_reclaimable_volumes(self):
        # A live unit has ~2 free LEBs because rootfs_data takes the rest;
        # the gate must count the fit + rootfs_data LEBs the upgrade frees.
        import tempfile
        p=T/'an7581/base-files/lib/upgrade/platform.sh'
        with tempfile.TemporaryDirectory(prefix='wiro-space-') as td:
            td=Path(td); dev=td/'ubi0'; dev.mkdir()
            (dev/'eraseblock_size').write_text('126976\n')
            (dev/'avail_eraseblocks').write_text('2\n')
            for vol,ebs in (('ubi0_4','694'),('ubi0_5','3287')):
                (td/vol).mkdir(); (td/vol/'reserved_ebs').write_text(ebs+'\n')
            img=td/'image.itb'
            for size,want in ((22*1024*1024,0),(600*1024*1024,1)):
                with open(img,'wb') as f: f.truncate(size)
                lines=["board_name() { printf wiro,xg2010g; }",
                       "nand_find_ubi() { printf ubi0; }",
                       "nand_find_volume() { case \"$2\" in fit) printf ubi0_4;; rootfs_data) printf ubi0_5;; esac; }",
                       ". '"+str(p)+"'",
                       "WIRO_UBI_SYSFS='"+str(td)+"'",
                       "wiro_ubi_dev='"+str(dev)+"'",
                       "wiro_space_ok '"+str(img)+"'"]
                r=run(['sh','-c',chr(10).join(lines)])
                self.assertEqual(r.returncode,want,(size,r.stdout,r.stderr))
                if want: self.assertIn('not enough UBI space',r.stderr)

    def test_do_upgrade_refuses_without_hash_tool(self):
        # The stage2 ramdisk once lacked sha256sum/stat: the gate must refuse
        # before nand_do_flash_file instead of writing and failing afterwards.
        import tempfile
        p=T/'an7581/base-files/lib/upgrade/platform.sh'
        with tempfile.TemporaryDirectory(prefix='wiro-nohash-') as td:
            img=Path(td)/'image.itb'; img.write_bytes(b'x'*4096)
            lines=["export_fitblk_bootdev() { CI_METHOD=ubi; CI_UBIPART=ubi; CI_KERNPART=fit; }",
                   "nand_do_flash_file() { printf UNSAFE_WRITER; return 0; }",
                   "nand_do_upgrade_success() { printf UNSAFE_COMMIT; }",
                   "nand_do_upgrade_failed() { printf FAILED_PATH; }",
                   "sha256sum() { return 127; }",
                   ". '"+str(p)+"'",
                   "wiro_do_upgrade '"+str(img)+"'"]
            r=run(['sh','-c',chr(10).join(lines)])
            self.assertNotEqual(r.returncode,0,(r.stdout,r.stderr))
            self.assertIn('nothing was written',r.stderr)
            self.assertNotIn('UNSAFE_WRITER',r.stdout)
            self.assertNotIn('UNSAFE_COMMIT',r.stdout)

    def test_each_gate_stops_at_first_failure(self):
        # A gate must fail when ANY check fails, not only when the last one does.
        p=T/'an7581/base-files/lib/upgrade/platform.sh'
        lines=["fit_check_image() { return 1; }",
               "fwtool() { printf '{\"supported_devices\":[\"wiro,xg2010g\"],\"compat_version\":\"1.0\"}' > \"$3\"; }",
               "jsonfilter() { case \"$4\" in *supported*) echo wiro,xg2010g;; *) echo 1.0;; esac; }",
               "strings() { echo wiro,xg2010g; }",
               ". '"+str(p)+"'",
               "wiro_image_ok /nonexistent"]
        r=run(['sh','-c',chr(10).join(lines)])
        self.assertNotEqual(r.returncode,0,(r.stdout,r.stderr))
        self.assertIn('not a hash-verified FIT',r.stderr)
        self.assertNotIn('no metadata',r.stderr)

    def _stage2_path(self, td, drop=()):
        # A bin dir holding only what lib/upgrade/stage2 copies into the
        # sysupgrade ramdisk plus RAMFS_COPY_BIN, linked to the host tools.
        import shutil
        stage2=(R/'package/base-files/files/lib/upgrade/stage2').read_text()
        block=stage2.split('for binary in',1)[1].split('\n\tdo\n',1)[0]
        text=(T/'an7581/base-files/lib/upgrade/platform.sh').read_text()
        copy=text.split("RAMFS_COPY_BIN='",1)[1].split("'",1)[0].split()
        names={w.rsplit('/',1)[-1].strip("'") for w in block.replace('\\',' ').split()
               if not w.startswith('$')} | set(copy)
        bindir=Path(td)/'bin'; bindir.mkdir()
        for n in sorted(names-set(drop)):
            host=shutil.which(n)
            if host:
                (bindir/n).symlink_to(host)
        return str(bindir)

    def _readback(self, drop=()):
        import hashlib, os, tempfile
        p=T/'an7581/base-files/lib/upgrade/platform.sh'
        with tempfile.TemporaryDirectory(prefix='wiro-stage2-') as td:
            img=Path(td)/'image.itb'; data=os.urandom(300000); img.write_bytes(data)
            dev=Path(td)/'dev'; dev.mkdir(); (dev/'ubi0_4').write_bytes(data+b'\xff'*4096)
            sysfs=Path(td)/'sys'; (sysfs/'ubi0_4').mkdir(parents=True)
            (sysfs/'ubi0_4'/'data_bytes').write_text(str(len(data)+4096)+'\n')
            path=self._stage2_path(td,drop)
            lines=["nand_find_ubi() { echo ubi0; }",
                   "nand_find_volume() { echo ubi0_4; }",
                   "ubiupdatevol() { :; }",
                   ". '"+str(p)+"'",
                   "WIRO_UBI_SYSFS='"+str(sysfs)+"'; WIRO_DEV='"+str(dev)+"'",
                   "b=$(wiro_bytes '"+str(img)+"') && d=$(wiro_digest '"+str(img)+"') || exit 3",
                   "[ \"$d\" = '"+hashlib.sha256(data).hexdigest()+"' ] || exit 4",
                   "wiro_verify_written \"$b\" \"$d\""]
            return run(['/bin/sh','-c',chr(10).join(lines)],env={'PATH':path})

    def test_stage2_readback_runs_with_ramdisk_tools_only(self):
        # On hardware head was missing from the ramdisk and the readback
        # silently hashed nothing. Execute the real functions with only the
        # tools the ramdisk provides, and prove that dropping one is caught.
        r=self._readback()
        self.assertEqual(r.returncode,0,(r.stdout,r.stderr))
        for tool in ('head','sha256sum','wc','cut'):
            r=self._readback(drop=(tool,))
            self.assertNotEqual(r.returncode,0,'readback passed without '+tool)

    def test_board_defaults(self):
        net=(T/'an7581/base-files/etc/board.d/02_network').read_text()
        self.assertIn('ucidef_set_hostname "Wiro-XG2010G"',net)
        self.assertIn('wiro,xg2010g)',net)
        wiro_branch=net.split('wiro,xg2010g)',1)[1].split(';;',1)[0]
        self.assertIn('ucidef_set_interfaces_lan_wan "lan1 lan2 lan3 lan4" "pon0"',wiro_branch)
        compat=(T/'an7581/base-files/etc/board.d/05_compat-version').read_text()
        self.assertIn('ucidef_set_compat_version "1.0"',compat)
        leds=(T/'an7581/base-files/etc/board.d/01_leds').read_text()
        self.assertIn('"yellow:lan-4"',leds); self.assertIn('"green:lan-4"',leds)
        for f in ('etc/board.d/01_leds','etc/board.d/02_network','etc/board.d/05_compat-version'):
            self.assertEqual(run(['sh','-n',T/'an7581/base-files'/f]).returncode,0,f)
        env=(R/'package/boot/uboot-tools/uboot-envtools/files/airoha_an7581').read_text()
        wiro_env=env.split('wiro,xg2010g)',1)[1].split(';;',1)[0]
        self.assertNotIn('ubootenv_add',wiro_env)
        self.assertEqual(run(['sh','-n',R/'package/boot/uboot-tools/uboot-envtools/files/airoha_an7581']).returncode,0)
        preinit=R/'package/base-files/files/lib/preinit/04_wiro_netdev_names'
        self.assertTrue(preinit.is_file())
        self.assertEqual(run(['sh','-n',preinit]).returncode,0)
        t=preinit.read_text()
        self.assertIn('openwrt,netdev-name',t)
        self.assertIn('wiro,xg2010g',t)

    def test_branding_config_and_feeds(self):
        seed=(R/'project/config/xg2010g.config').read_text()
        for x in ['CONFIG_TARGET_PROFILE="DEVICE_gemtek_xg2010g-wiro"',
                  'CONFIG_VERSION_DIST="Wiro iStore"','CONFIG_VERSION_NUMBER="1.1"',
                  'CONFIG_VERSION_MANUFACTURER="Wiro"','CONFIG_VERSION_PRODUCT="XG2010G"',
                  'CONFIG_PACKAGE_wiro-brand=y','CONFIG_PACKAGE_luci-theme-argon=y',
                  'CONFIG_PACKAGE_luci-app-store=y','CONFIG_PACKAGE_luci-app-istorex=y',
                  'CONFIG_PACKAGE_quickstart=y','CONFIG_PACKAGE_luci-app-argon-config=y',
                  'CONFIG_PACKAGE_taskd=y','CONFIG_PACKAGE_luci-lib-taskd=y',
                  'CONFIG_PACKAGE_luci-lib-xterm=y','CONFIG_PACKAGE_xz-utils=y']:
            self.assertIn(x,seed,x)
        for stale in ['CONFIG_PACKAGE_xpon-agent=y','CONFIG_PACKAGE_luci-app-xpon=y',
                      'CONFIG_PACKAGE_igmpproxy=y','CONFIG_PACKAGE_kmod-mt7996e=y']:
            self.assertNotIn(stale,seed,stale)
        active=json.loads((R/'project/config/active-feeds.json').read_text())
        # Argon theme/config come from the kenzok8 feed: the standalone argon
        # and argonconfig feeds ship a root-level package Makefile that this
        # tree's scripts/feeds metadata step cannot index.
        for f in ('istore','kenzok8'):
            self.assertIn(f,active)
        self.assertEqual(json.loads((R/'project/source-lock.json').read_text())['active_feeds'],active)
        wanted=json.loads((R/'project/config/feed-packages.json').read_text())
        for f in ('luci-theme-argon','luci-app-argon-config','luci-app-store','taskd',
                  'luci-lib-taskd','luci-lib-xterm','luci-app-istorex','luci-app-quickstart','quickstart'):
            self.assertIn(f,wanted)
        brand=R/'package/wiro-brand/files/etc/uci-defaults/99-wiro-brand'
        self.assertTrue(brand.is_file())
        self.assertEqual(run(['sh','-n',brand]).returncode,0)
        t=brand.read_text()
        self.assertIn("luci.main.lang='zh_cn'",t)
        self.assertIn('/luci-static/argon',t)
        self.assertIn('wiro,xg2010g',t)
        self.assertIn('Wiro',(R/'package/base-files/files/etc/banner').read_text())
        # lab board files remain untouched
        for f in ('an7581-gemtek-xg2010g-ubi.dts','an7581-gemtek-xg2010g-openubi-lab.dts',
                  'an7581-gemtek-xg2010g-ram-lab.dts'):
            self.assertTrue((T/'dts'/f).is_file())

if __name__=='__main__': unittest.main(verbosity=2)
