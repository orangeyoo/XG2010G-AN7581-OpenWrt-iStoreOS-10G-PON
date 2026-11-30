import importlib.util
import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
BRAND = ROOT/'package/wiro-brand/files'
spec = importlib.util.spec_from_file_location('verify_images', ROOT/'project/scripts/verify_images.py')
gate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gate)


class WiroParityTests(unittest.TestCase):
    def test_resolved_packages_and_dns_provider(self):
        config = (ROOT/'project/config/resolved.config').read_text()
        gate.check_parity_packages(set(re.findall(r'^CONFIG_PACKAGE_(\S+)=y$', config, re.M)), 'resolved config')
        for name in ('openclash', 'passwall_packages', 'passwall_luci', 'nikki', 'poweroffdevice'):
            self.assertIn(f'# CONFIG_FEED_{name} is not set', config)

    def test_manifest_gate_rejects_missing_app_or_catalog(self):
        for name in ('luci-app-nikki', 'luci-i18n-quickstart-zh-cn',
                     'luci-app-dockerman', 'luci-i18n-dockerman-zh-cn', 'luci-lib-docker'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                gate.check_parity_packages(gate.PARITY_PACKAGES - {name}, 'manifest')

    def test_classic_dockerman_local_recipes_and_catalog(self):
        feeds = json.loads((ROOT/'project/config/feed-packages.json').read_text())
        for name in ('luci-app-dockerman', 'luci-lib-docker', 'luci-i18n-dockerman-zh-cn'):
            self.assertNotIn(name, feeds)
        app = ROOT/'package/luci-app-dockerman'
        recipe = (app/'Makefile').read_text()
        self.assertRegex(recipe, r'(?m)^PKG_VERSION:=0\.5\.13\.20241008$')
        self.assertIn('+luci-compat', recipe)
        self.assertIn('+luci-lib-docker', recipe)
        self.assertIn('+luci-lib-jsonc', (ROOT/'package/luci-lib-docker/Makefile').read_text())
        self.assertTrue((app/'luasrc/controller/dockerman.lua').is_file())
        self.assertTrue((app/'po/zh_Hans/dockerman.po').is_file())

    def test_image_gate_requires_classic_dockerman_version_and_controller(self):
        package, version = 'luci-app-dockerman', '0.5.13.20241008-r1'
        manifest = {package: version}
        apkdb = f'P:luci-base\nV:1-r1\n\nP:{package}\nV:{version}\n\n'
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            controller = root/'usr/lib/lua/luci/controller/dockerman.lua'
            with self.assertRaisesRegex(ValueError, 'dockerman.lua'):
                gate.check_classic_dockerman(root, manifest, apkdb)
            controller.parent.mkdir(parents=True)
            controller.write_text('return {}\n')
            (root/'usr/lib/lua/luci/docker.lua').write_text('return {}\n')
            self.assertEqual(gate.check_classic_dockerman(root, manifest, apkdb)['version'], version)
            for wrong in ('0.5.13.20241008-r2', '26.301.12345~0000000'):
                with self.subTest(wrong=wrong):
                    with self.assertRaisesRegex(ValueError, 'manifest'):
                        gate.check_classic_dockerman(root, {package: wrong}, apkdb)
                    with self.assertRaisesRegex(ValueError, 'APK database'):
                        gate.check_classic_dockerman(root, manifest, apkdb.replace(version, wrong))
            js_menu = root/'usr/share/luci/menu.d/luci-app-dockerman.json'
            js_menu.parent.mkdir(parents=True)
            js_menu.write_text('{}\n')
            with self.assertRaisesRegex(ValueError, 'JS DockerMan'):
                gate.check_classic_dockerman(root, manifest, apkdb)

    def test_manifest_gate_rejects_lab_access_and_second_dns_provider(self):
        for name in ('luci-app-xg2010g-access', 'dnsmasq'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                gate.check_parity_packages(gate.PARITY_PACKAGES | {name}, 'manifest')

    def test_factory_credential_only_replaces_empty_wiro_root(self):
        with tempfile.TemporaryDirectory() as tmp:
            board, shadow = Path(tmp)/'board_name', Path(tmp)/'shadow'
            code = (BRAND/'etc/uci-defaults/49-wiro-root-credential').read_text()
            code = code.replace('/tmp/sysinfo/board_name', str(board)).replace('/etc/shadow', str(shadow))
            initial = 'root::0:0:99999:7:::\nother:!:0:0:99999:7:::\n'
            for model, field in (('other,board', ''), ('wiro,xg2010g', '!'),
                                 ('wiro,xg2010g', '*'), ('wiro,xg2010g', '$5$salt$owner'), ('wiro,xg2010g', '')):
                with self.subTest(model=model, field=field):
                    board.write_text(model+'\n')
                    before = initial.replace('root::', f'root:{field}:')
                    shadow.write_text(before)
                    subprocess.run(['sh', '-c', code], check=True)
                    if model == 'wiro,xg2010g' and not field:
                        hashed = shadow.read_text().split(':', 2)[1]
                        salt = hashed.split('$')[2]
                        want = subprocess.check_output(['openssl', 'passwd', '-5', '-salt', salt, 'password'], text=True).strip()
                        self.assertEqual(hashed, want)
                        self.assertEqual(shadow.read_text(), before.replace('root::', f'root:{want}:'))
                        subprocess.run(['sh', '-c', code], check=True)
                        self.assertEqual(shadow.read_text().split(':', 2)[1], want)
                    else:
                        self.assertEqual(shadow.read_text(), before)
            shadow.write_text('other:!:::::::\n')
            self.assertNotEqual(subprocess.run(['sh', '-c', code]).returncode, 0)
            self.assertEqual(shadow.read_text(), 'other:!:::::::\n')

    def test_login_hint_helper_is_idempotent(self):
        buttons = {'argon': '\t<input type="submit" value="{{ _(\'Log in\') }}" class="cbi-button" />\n'}
        with tempfile.TemporaryDirectory() as tmp:
            themes = Path(tmp)/'usr/share/ucode/luci/template/themes'
            originals = {}
            for name in gate.PARITY_THEMES:
                button = buttons.get(name, '\t<button class="btn cbi-button-positive important">x</button>\n')
                originals[name] = '<form>\n\t</form>\n' + button + '<div>Existing template content</div>\n'
                (themes/name).mkdir(parents=True)
                (themes/name/'sysauth.ut').write_text(originals[name])
            for _ in range(2):
                subprocess.run(['sh', BRAND/'login-hint.sh', tmp], check=True)
            for name in gate.PARITY_THEMES:
                text = (themes/name/'sysauth.ut').read_text()
                self.assertEqual(text.replace(gate.PARITY_HINT+'\n', ''), originals[name])
                self.assertEqual(text.count(gate.PARITY_HINT), 1)
                # The QQ group hint sits above the login button.
                self.assertLess(text.find(gate.PARITY_HINT), text.find('\t<', text.find('</form>')))

    def test_login_page_defaults_to_local_wallpaper(self):
        # The Argon login template fetches online wallpapers synchronously.
        brand = (BRAND/'etc/uci-defaults/99-wiro-brand').read_text()
        self.assertIn("uci -q set argon.@global[0].online_wallpaper='none'", brand)
        self.assertIn("wiro_wallpaper_default)\" != 1", brand)
        self.assertEqual(subprocess.run(['sh', '-n', BRAND/'etc/uci-defaults/99-wiro-brand']).returncode, 0)

    def test_service_boot_policy_is_wiro_scoped(self):
        rules = (ROOT/'include/rootfs.mk').read_text()
        self.assertIn('if [ -f ./etc/uci-defaults/zz-wiro-services ]; then', rules)
        self.assertIn('$$disabled_services adguardhome dockerd openclash', rules)
        defaults = (BRAND/'etc/uci-defaults/zz-wiro-services').read_text()
        self.assertIn("= 'wiro,xg2010g' ] || exit 0", defaults)
        self.assertIn('if [ ! -s "${agh_config:-/etc/adguardhome/adguardhome.yaml}" ]; then', defaults)
        self.assertIn('/etc/init.d/adguardhome disable', defaults)
