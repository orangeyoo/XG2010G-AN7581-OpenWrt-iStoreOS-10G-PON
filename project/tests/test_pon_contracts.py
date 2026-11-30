#!/usr/bin/env python3
"""Airoha PON stack contracts for the Wiro XG2010G tree; offline only.

python3 -I project/tests/test_pon_contracts.py

Covers the PON integration: ported kernel patches 9999-420..422, the
vendored openwrt-pon-drivers/openwrt-pon-userspace packages (pinned,
offline Rust builds), the XG2010G PON DT binding, the image recipe and
the image-gate helpers that check them.
"""
from pathlib import Path
import hashlib
import importlib.util
import json
import re
import shutil
import struct
import subprocess
import tempfile
import unittest

R = Path(__file__).resolve().parents[2]
T = R / 'target/linux/airoha'
P = R / 'package/airoha-pon'
U = P / 'openwrt-pon-userspace'
D = P / 'openwrt-pon-drivers'
MAC = '/soc/ethernet@1fb64000'
FE = '/soc/i2c0@1fbf8000/optical-front-end@50'
GDM2 = '/soc/ethernet@1fb50000/ethernet@2'
PORTED = ['9999-420-net-pcs-airoha-add-AN7581-PON-line-modes.patch',
          '9999-421-net-airoha-add-AN7581-PON-data-and-control-paths.patch',
          '9999-422-net-airoha-add-PON-PPE-offload-metadata.patch']


def run(args, **kw):
    return subprocess.run([str(x) for x in args], text=True, capture_output=True, **kw)


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


gate = module('pon_image_gate', R/'project/scripts/verify_images.py')
dts_gate = module('pon_dts_gate', R/'project/scripts/dts_driver_check.py')


class AirohaPonContracts(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        for tool in ('cpp', 'dtc', 'fdtget'):
            if not shutil.which(tool):
                raise RuntimeError('Missing tool: ' + tool)
        c.tmp = tempfile.TemporaryDirectory(prefix='pon-contract-')
        c.addClassCleanup(c.tmp.cleanup)
        c.dtb = Path(c.tmp.name) / 'wiro.dtb'
        pp = run(['cpp', '-nostdinc', '-undef', '-D__DTS__', '-x', 'assembler-with-cpp',
                  '-I', T/'dts', '-I', R/'sources/airoha-kernel/include',
                  T/'dts/an7581-gemtek-xg2010g-wiro.dts'])
        if pp.returncode:
            raise RuntimeError(pp.stderr)
        dt = run(['dtc', '-@', '-I', 'dts', '-O', 'dtb', '-o', c.dtb, '-'], input=pp.stdout)
        if dt.returncode:
            raise RuntimeError(dt.stderr)
        c.nodes = gate.fdt(c.dtb.read_bytes())

    def prop(self, n, k, t='s'):
        p = run(['fdtget', '-t', t, self.dtb, n, k])
        return p.stdout.strip() if p.returncode == 0 else None

    # ---------------- kernel ----------------
    def test_kernel_series_replaced(self):
        names = sorted(p.name for p in (T/'patches-6.18').glob('9999-4*.patch'))
        self.assertEqual(names, ['9999-412-net-airoha-keep-fraglist-gro-opt-in-for-routed-multicast.patch']
                         + PORTED + ['9999-423-net-airoha-ppe-select-gdm-port-nbq.patch',
                                     '9999-424-net-airoha-gdm4-per-port-qos-channel.patch',
                                     '9999-425-net-airoha-clear-mib-per-serdes-port.patch',
                                     '9999-426-net-pcs-airoha-reset-only-on-speed-change.patch'])
        for name in PORTED:
            text = (T/'patches-6.18'/name).read_text()
            self.assertIn('From: pbs05 <27010143+pbs05@users.noreply.github.com>', text, name)
            self.assertIn('ported from pbs05/ponwrt', text, name)
        eth = (T/'patches-6.18'/PORTED[1]).read_text()
        for symbol in ('airoha_eth_pon_register_controller', 'airoha_eth_pon_xmit_control',
                       'AIROHA_PRIV_F_PON', 'airoha,pon-data-path', '+++ b/include/linux/airoha-eth.h'):
            self.assertIn(symbol, eth)
        self.assertNotIn('AIROHA_DEV_F_PON', eth)
        cfg = (T/'an7581/config-6.18').read_text()
        for stale in ('CONFIG_XPON', 'CONFIG_AIROHA_XPON', 'CONFIG_OPTICAL_FRONTEND', 'CONFIG_OF_CONFIGFS'):
            self.assertNotIn(stale, cfg)
        mk = (T/'modules.mk').read_text()
        self.assertNotIn('KernelPackage/airoha-xpon', mk)
        self.assertNotIn('xpon', mk.lower())

    # ---------------- vendored packages ----------------
    def test_provenance_pinned(self):
        text = (P/'PROVENANCE').read_text()
        for repo in ('openwrt-pon-drivers', 'openwrt-pon-userspace', 'ponwrt'):
            self.assertIsNotNone(re.search(r'^' + repo + r'\b.*\b[0-9a-f]{40}$', text, re.M), repo)
        for pkg in (D/'airoha-xpon', D/'airoha-pon-frontends', U/'airoha-ponctl',
                    U/'airoha-pon-daemons', U/'airoha-pon-debug', U/'luci-app-pon', U/'luci-app-iptv'):
            self.assertTrue((pkg/'Makefile').is_file(), pkg)
        self.assertIn('GNU GENERAL PUBLIC LICENSE', (D/'LICENSE').read_text())
        self.assertTrue((U/'LICENSES/Apache-2.0').is_file())

    def test_rust_builds_offline(self):
        ponctl = (U/'airoha-ponctl/Makefile').read_text()
        self.assertIn('Build/Compile=$(call Build/Compile/Cargo,,--offline)', ponctl)
        pond = (U/'airoha-pon-daemons/Makefile').read_text()
        self.assertIn('--offline', pond)
        self.assertIn('source.crates-io.replace-with="vendored-sources"', pond)
        self.assertIn('$(CP) ./src/src ./src/vendor $(PKG_BUILD_DIR)/', pond)
        lock = (U/'airoha-ponctl/src/Cargo.lock').read_text()
        self.assertNotIn('checksum', lock)  # no registry dependencies

    def test_vendored_crates_match_lock(self):
        lock = (U/'airoha-pon-daemons/src/Cargo.lock').read_text()
        vendor = U/'airoha-pon-daemons/src/vendor'
        wanted = {}
        for block in lock.split('[[package]]')[1:]:
            fields = dict(re.findall(r'^(name|version|checksum) = "([^"]+)"', block, re.M))
            if 'checksum' in fields:
                wanted[f"{fields['name']}-{fields['version']}"] = fields['checksum']
        self.assertEqual(set(wanted), {p.name for p in vendor.iterdir()})
        for name, checksum in wanted.items():
            meta = json.loads((vendor/name/'.cargo-checksum.json').read_text())
            self.assertEqual(meta['package'], checksum, name)
            for rel, digest in meta['files'].items():
                self.assertEqual(hashlib.sha256((vendor/name/rel).read_bytes()).hexdigest(),
                                 digest, f'{name}/{rel}')

    def test_firmware_pinned(self):
        for name, (limit, digest) in gate.EN7572_FIRMWARE.items():
            data = (D/'airoha-pon-frontends/firmware'/Path(name).name).read_bytes()
            self.assertTrue(0 < len(data) <= limit and len(data) % 4 == 0, name)
            self.assertEqual(hashlib.sha256(data).hexdigest(), digest, name)
        mk = (D/'airoha-pon-frontends/Makefile').read_text()
        self.assertIn('$(1)/lib/firmware/airoha/en7572/A60993.elf.pm', mk)

    def test_luci_views_parse(self):
        for f in sorted((U/'luci-app-pon/htdocs').rglob('*.js')) + sorted((U/'luci-app-iptv/htdocs').rglob('*.js')):
            self.assertEqual(run(['node', '--check', f]).returncode, 0, f)
        for f in (U/'luci-app-iptv/root/usr/libexec/iptv-apply', U/'luci-app-iptv/root/etc/init.d/iptv',
                  U/'airoha-ponctl/files/pon.init', U/'airoha-pon-daemons/files/airoha-pond.init'):
            self.assertEqual(run(['sh', '-n', f]).returncode, 0, f)
        menu = json.loads((U/'luci-app-pon/root/usr/share/luci/menu.d/luci-app-pon.json').read_text())
        self.assertIn('admin/network/pon/status', menu)

    def test_control_netdevs_have_link_kind(self):
        # iStore's port page lists every NIC without a link kind; omci0/oam0
        # would push the LAN/WAN columns off screen.
        src = D/'airoha-xpon/src'
        for name, kind in (('omci', 'airoha-omci'), ('oam', 'airoha-oam')):
            text = (src/f'airoha-xpon-{name}.c').read_text()
            self.assertIn(f'.kind = "{kind}"', text)
            self.assertIn(f'netdev->rtnl_link_ops = &airoha_xpon_{name}_link_ops;', text)

    def test_pon_internet_page(self):
        menu = json.loads((U/'luci-app-pon/root/usr/share/luci/menu.d/luci-app-pon.json').read_text())
        self.assertEqual(menu['admin/network/pon/internet']['action']['path'], 'pon/internet')
        acl = json.loads((U/'luci-app-pon/root/usr/share/rpcd/acl.d/luci-app-pon.json').read_text())
        self.assertIn('network', acl['luci-app-pon']['write']['uci'])
        view = (U/'luci-app-pon/htdocs/luci-static/resources/view/pon/internet.js').read_text()
        for needle in ("o.value('pppoe'", "uci.set('network', 'wan', 'username'",
                       "uci.set('network', vsid, 'type', '8021q')", "var PON_DEVICE = 'pon0';",
                       "o.value('off'", "var device = bridgeOf(lower) || lower;"):
            self.assertIn(needle, view)

    def test_pon_identity_applies_on_reload(self):
        init = (U/'airoha-ponctl/files/pon.init').read_text()
        self.assertIn('restart_if_pending "$device" "$registration"', init)
        self.assertIn('"$xpon/active_serial_number"', init)
        self.assertIn("grep -q '^mode_pending: 1$'", init)
        self.assertIn('ip link set "$device" down && ip link set "$device" up', init)
        self.assertEqual(run(['sh', '-n', U/'airoha-ponctl/files/pon.init']).returncode, 0)

    def test_lanport_per_port_interfaces(self):
        pkg = R/'package/wiro-lanport/luci-proto-lanport'
        recipe = (T/'image/an7581.mk').read_text().split(
            'define Device/gemtek_xg2010g-wiro', 1)[1].split('endef', 1)[0]
        for name in ('luci-proto-lanport', 'luci-i18n-lanport-zh-cn'):
            self.assertIn(name, recipe.split())
            self.assertIn(f'CONFIG_PACKAGE_{name}=y', (R/'project/config/resolved.config').read_text())
        proto = pkg/'root/lib/netifd/proto/lanport.sh'
        self.assertTrue(proto.stat().st_mode & 0o111)
        self.assertIn('add_protocol lanport', proto.read_text())
        js = pkg/'htdocs/luci-static/resources/protocol/lanport.js'
        self.assertEqual(run(['node', '--check', js]).returncode, 0)
        self.assertIn("network.registerProtocol('lanport'", js.read_text())
        defaults = pkg/'root/etc/uci-defaults/95-wiro-lanport'
        self.assertEqual(run(['sh', '-n', defaults]).returncode, 0)

    def test_lanport_migration(self):
        """First boot gives lan1..lan4 their own interfaces and keeps a PON bridge."""
        defaults = R/'package/wiro-lanport/luci-proto-lanport/root/etc/uci-defaults/95-wiro-lanport'
        uci = str(R.parent/'xg2010g-uci-host/bin/uci')
        if not Path(uci).exists():
            self.skipTest('host uci absent; run project/scripts/host_uci.py')
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp)/'config'; cfg.mkdir()
            (cfg/'network').write_text(
                "config device\n\toption name 'br-lan'\n\toption type 'bridge'\n"
                "\tlist ports 'lan1'\n\tlist ports 'lan3'\n\tlist ports 'lan4'\n\n"
                "config interface 'lan'\n\toption device 'br-lan'\n\toption proto 'static'\n\n"
                "config device 'pon_bridge'\n\toption name 'br-ponwan'\n\toption type 'bridge'\n"
                "\tlist ports 'pon0.10'\n\tlist ports 'lan2'\n\n"
                "config interface 'ponwan'\n\toption device 'br-ponwan'\n\toption proto 'none'\n")
            bindir = Path(tmp)/'bin'; bindir.mkdir()
            (bindir/'uci').write_text(f'#!/bin/sh\nexec {uci} -c {cfg} "$@"\n')
            (bindir/'uci').chmod(0o755)
            funcs = Path(tmp)/'functions.sh'
            funcs.write_text(
                'config_load() { :; }\n'
                'config_foreach() { cb=$1; shift; t=$1; shift; '
                'for s in $(uci show network | sed -n "s/^network\\.\\([^.=]*\\)=$t$/\\1/p"); do $cb $s "$@"; done; }\n'
                'config_get() { eval "$1=\\"$(uci -q get network.$2.$3)\\""; }\n')
            script = defaults.read_text().replace(
                "[ \"$(cat /tmp/sysinfo/board_name 2>/dev/null)\" = 'wiro,xg2010g' ] || exit 0", '').replace(
                '. /lib/functions.sh', f'. {funcs}')
            res = run(['sh', '-c', script], env={'PATH': f'{bindir}:/usr/bin:/bin'})
            self.assertEqual(res.returncode, 0, res.stderr)
            show = run([bindir/'uci', 'show', 'network']).stdout
            for port in ('lan1', 'lan3', 'lan4'):
                self.assertIn(f"network.{port}.role='lan'", show)
                self.assertIn(f"network.{port}.device='{port}'", show)
            self.assertIn("network.lan2.role='bridge'", show)
            self.assertIn("network.lan2.vlan='10'", show)
            self.assertIn("network.lan2.device='br-ponwan'", show)
            self.assertNotIn('network.ponwan=', show)

    def test_gpon_line_supported(self):
        src = D/'airoha-xpon/src'
        modes = (src/'airoha-xpon-mode.c').read_text()
        gpon = modes.split('.mode = AIROHA_XPON_MODE_GPON,', 1)[1].split('},', 1)[0]
        self.assertIn('.mac_supported = true', gpon)
        self.assertIn('AIROHA_PON_FRONTEND_MODE_GPON', gpon)
        objs = (src/'Makefile').read_text()
        for obj in ('airoha-xpon-gpon.o', 'airoha-xpon-gpon-ploam.o'):
            self.assertIn(obj, objs)
            self.assertTrue((src/obj.replace('.o', '.c')).is_file(), obj)
        main = (src/'airoha-xpon-main.c').read_text()
        self.assertIn('devm_platform_ioremap_resource_byname(pdev, "gpon")', main)
        self.assertIn('airoha_xpon_gpon_init(xpon)', main)
        gpon_c = (src/'airoha-xpon-gpon.c').read_text()
        # AN7581 never enables the GEPON PHY interrupt and resets the MAC per session.
        self.assertIn('AIROHA_GPON_SCU_MAC_RESET', gpon_c)
        self.assertIn('AIROHA_PCS_PON_MODE_GPON', gpon_c)
        self.assertIn('gpon', self.prop(MAC, 'reg-names').split())
        luci = (U/'luci-app-pon/htdocs/luci-static/resources/view/pon/config.js').read_text()
        self.assertIn("o.value('gpon', _('GPON'));", luci)
        self.assertIn("o.depends('mode', 'gpon');", luci)
        self.assertIn('"gpon" => Some(Self::Gpon)', (U/'airoha-ponctl/src/src/netlink.rs').read_text())

    # ---------------- DT binding ----------------
    def test_dt_pon_binding(self):
        self.assertEqual(self.prop(MAC, 'compatible'), 'airoha,an7581-xpon-mac')
        self.assertEqual(self.prop(MAC, 'status'), 'okay')
        self.assertEqual(self.prop(MAC, 'optical-front-end', 'x'), self.prop(FE, 'phandle', 'x'))
        self.assertEqual(self.prop(MAC, 'data-path', 'x'), self.prop(GDM2, 'phandle', 'x'))
        self.assertEqual(self.prop(MAC, 'nvmem-cell-names'), 'pon-serial')
        self.assertEqual(self.prop(MAC, 'pcs-handle', 'x'), self.prop('/soc/pcs@1fa08000', 'phandle', 'x'))
        self.assertEqual(self.prop('/soc/pcs@1fa08000', 'status'), 'okay')
        self.assertEqual(self.prop(GDM2, 'status'), 'okay')
        self.assertIsNotNone(run(['fdtget', self.dtb, GDM2, 'airoha,pon-data-path']).returncode == 0 or None)
        self.assertEqual(self.prop(FE, 'compatible'), 'airoha,en7572')
        self.assertEqual(self.prop(FE, 'nvmem-cell-names'), 'calibration')
        for gone in ('/phy@1faf0000', '/xmac@1fb60000'):
            self.assertNotIn(gone, self.nodes)

    def test_dt_tx_disable_outside_pon_mux(self):
        patches = T/'patches-6.18'
        baseline = next(patches.glob('180-01-*pinctrl*.patch')).read_text()
        diff = baseline.split('+++ b/drivers/pinctrl/airoha/pinctrl-airoha.c\n', 1)[1].split('\ndiff --git ', 1)[0]
        source = Path(self.tmp.name)/'pinctrl-airoha.c'
        source.write_text('\n'.join(l[1:] for l in diff.splitlines() if l.startswith('+')) + '\n')
        old = gate.en7581_mux_groups(source.read_text())
        result = run(['patch', '--fuzz=0', source, next(patches.glob('203-08-*TX_DISABLE*.patch'))])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        groups = gate.en7581_mux_groups(source.read_text())
        nodes = gate.fdt(self.dtb.read_bytes())
        gate.check_wiro_pinctrl(nodes, groups)
        with self.assertRaisesRegex(ValueError, 'GPIO38'):
            gate.check_wiro_pinctrl(nodes, old)
        fe = nodes[FE]
        fe['tx-disable-gpios'] = fe['tx-disable-gpios'][:-4] + struct.pack('>I', 1)
        with self.assertRaisesRegex(ValueError, 'active-high GPIO38'):
            gate.check_wiro_pinctrl(nodes, groups)

    def test_dts_driver_gate(self):
        nodes = gate.fdt(self.dtb.read_bytes())
        compatibles = set(dts_gate.XPON_NODES.values())
        dts_gate.check_xpon_nodes(nodes, compatibles)
        with self.assertRaisesRegex(ValueError, 'airoha,en7572 has no driver'):
            dts_gate.check_xpon_nodes(nodes, compatibles - {'airoha,en7572'})
        nodes[MAC]['status'] = b'disabled\0'
        with self.assertRaisesRegex(ValueError, 'expected airoha,an7581-xpon-mac'):
            dts_gate.check_xpon_nodes(nodes, compatibles)
        harvested = set(re.findall(r'\.compatible\s*=\s*"([^"]+)"',
                                   ''.join(p.read_text() for p in D.rglob('*.c'))))
        self.assertTrue({'airoha,an7581-xpon-mac', 'airoha,en7572'} <= harvested)

    # ---------------- image ----------------
    def test_image_recipe_and_network(self):
        recipe = (T/'image/an7581.mk').read_text().split(
            'define Device/gemtek_xg2010g-wiro', 1)[1].split('endef', 1)[0]
        for pkg in ('kmod-airoha-en7572', 'kmod-airoha-xpon', 'airoha-ponctl', 'airoha-pond',
                    'airoha-pon-debug', 'luci-app-pon', 'luci-i18n-pon-zh-cn',
                    'luci-app-iptv', 'luci-i18n-iptv-zh-cn'):
            self.assertIn(pkg, recipe.split(), pkg)
        for pkg in ('xpon-agent', 'luci-app-xpon', 'xpon-optical', 'luci-app-wiro-pon',
                    'luci-app-wiro-iptv', 'msd-lite', 'kmod-xpon-core'):
            self.assertNotIn(pkg, recipe.split(), pkg)
        net = (T/'an7581/base-files/etc/board.d/02_network').read_text()
        board = net.split('wiro,xg2010g)', 1)[1].split(';;', 1)[0]
        self.assertIn('ucidef_set_interfaces_lan_wan "lan1 lan2 lan3 lan4" "pon0"', board)
        for name in ('xg2010g.config', 'resolved.config'):
            text = (R/'project/config'/name).read_text()
            for stale in ('xpon-optical', 'xpon-agent', 'luci-app-wiro-iptv', 'msd-lite'):
                self.assertNotIn('CONFIG_PACKAGE_' + stale + '=y', text, name)

    def test_image_gate_pon_stack(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'etc/modules.d').mkdir(parents=True)
            (root/'etc/modules.d/airoha-pon').write_text(
                'airoha-pon-frontend-core\nairoha-en7572\nairoha-xpon\n')
            for name in gate.PON_FILES:
                (root/name).parent.mkdir(parents=True, exist_ok=True)
                (root/name).write_text('')
            shutil.copyfile(U/'airoha-ponctl/files/pon.config', root/'etc/config/pon')
            for name in gate.EN7572_FIRMWARE:
                (root/name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(D/'airoha-pon-frontends/firmware'/Path(name).name, root/name)
            gate.check_pon_stack(root)
            (root/'etc/modules.d/airoha-pon').write_text('airoha-xpon\n')
            with self.assertRaisesRegex(ValueError, 'not auto-loaded'):
                gate.check_pon_stack(root)
            (root/'etc/modules.d/airoha-pon').write_text(
                'airoha-pon-frontend-core\nairoha-en7572\nairoha-xpon\n')
            legacy = root/gate.LEGACY_PON_FILES[0]
            legacy.parent.mkdir(parents=True, exist_ok=True)
            legacy.write_text('')
            with self.assertRaisesRegex(ValueError, 'Superseded'):
                gate.check_pon_stack(root)
            legacy.unlink()
            fw = root/next(iter(gate.EN7572_FIRMWARE))
            fw.write_bytes(b'fake')
            with self.assertRaisesRegex(ValueError, 'pinned image'):
                gate.check_pon_stack(root)


if __name__ == '__main__':
    unittest.main()
