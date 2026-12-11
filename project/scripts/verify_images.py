#!/usr/bin/env python3
"""Verify read-only open-UBI and NAND-disabled RAM FITs; never flash."""
import argparse
import gzip
import hashlib
import json
import lzma
from pathlib import Path
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROFILE = 'gemtek_xg2010g-wiro'
NAND = '/soc/spi@1fa10000/nand@0'

def fdt(data):
    if len(data) < 40 or data[:4] != bytes.fromhex('d00dfeed'):
        raise ValueError('Invalid FDT header')
    h = struct.unpack_from('>10I', data)
    total, pos, strings_pos = h[1:4]
    if (not 40 <= total <= len(data) or h[5] < 16 or pos < 40 or
            strings_pos < 40 or pos + h[9] > total or strings_pos + h[8] > total):
        raise ValueError('Invalid FDT layout')
    strings, end = data[strings_pos:strings_pos+h[8]], pos+h[9]
    nodes, stack, finished = {}, [], False
    while pos + 4 <= end:
        token, = struct.unpack_from('>I', data, pos)
        pos += 4
        if token == 1:
            stop = data.index(0, pos, end)
            stack.append(data[pos:stop].decode())
            pos = (stop+4) & ~3
            name = '/' + '/'.join(stack[1:])
            if name in nodes: raise ValueError('Duplicate FDT node')
            nodes[name] = {}
        elif token == 2:
            if not stack: raise ValueError('Unbalanced FDT')
            stack.pop()
        elif token == 3:
            if not stack or pos+8 > end: raise ValueError('Invalid property')
            size, offset = struct.unpack_from('>II', data, pos)
            pos += 8
            if pos+size > end or offset >= len(strings): raise ValueError('Truncated property')
            name = strings[offset:strings.index(0, offset)].decode()
            props = nodes['/' + '/'.join(stack[1:])]
            if name in props: raise ValueError('Duplicate property')
            props[name] = data[pos:pos+size]
            pos = (pos+size+3) & ~3
        elif token == 4:
            continue
        elif token == 9:
            if stack: raise ValueError('Unbalanced FDT end')
            finished = True
            break
        else:
            raise ValueError('Unknown FDT token')
    if not finished: raise ValueError('FDT end token missing')
    return nodes

def text(value):
    return value.rstrip(b'\0').decode()

def strings(value):
    return [x.decode() for x in value.rstrip(b'\0').split(b'\0') if x]

def integer(value):
    if len(value) not in (4, 8): raise ValueError('Invalid FIT integer')
    return int.from_bytes(value, 'big')

def payload(data, props):
    if 'data' in props:
        return props['data'], None
    length = integer(props.get('data-size', b''))
    if 'data-position' in props:
        offset = integer(props['data-position'])
    elif 'data-offset' in props:
        offset = int.from_bytes(data[4:8], 'big') + integer(props['data-offset'])
    else:
        raise ValueError('FIT payload absent')
    if length <= 0 or offset < int.from_bytes(data[4:8], 'big') or offset+length > len(data):
        raise ValueError('FIT payload outside image')
    return data[offset:offset+length], offset

def decoded(blob, props):
    method = text(props.get('compression', b'none'))
    if method == 'none': return blob
    if method == 'gzip': return gzip.decompress(blob)
    if method == 'lzma': return lzma.decompress(blob)
    raise ValueError('Unsupported compression: '+method)

XPON_MAC = '/soc/ethernet@1fb64000'
XPON_FRONTEND = '/soc/i2c0@1fbf8000/optical-front-end@50'
EN7581_PINCTRL = b'airoha,en7581-pinctrl\0'


def en7581_mux_groups(source):
    """Read ownership from the effective kernel driver, not from a DT copy."""
    table = re.search(r'struct pingroup en7581_pinctrl_groups\[\]\s*=\s*\{(.*?)\};',
                      source, re.S)
    if not table or not re.search(r'\.strict\s*=\s*true\s*,', source):
        raise ValueError('Missing strict EN7581 pinctrl group table')
    groups = {}
    for name, symbol in re.findall(r'PINCTRL_PIN_GROUP\("([^"]+)",\s*(\w+)\)', table[1]):
        pins = re.search(r'\b' + symbol + r'_pins\[\]\s*=\s*\{([\d,\s]+)\};', source)
        if pins:
            groups[name] = {int(pin) for pin in re.findall(r'\d+', pins[1])}
    return groups


def cells(value):
    if len(value) % 4:
        raise ValueError('Malformed DT cell array')
    return tuple(v for (v,) in struct.iter_unpack('>I', value))


def check_wiro_pinctrl(nodes, groups):
    """Reject GPIOs also claimed by a mux state of the same Wiro DT node.

    Out-of-tree PON binding: the EN7572 front end owns active-high GPIO38 TX_DISABLE and
    the xPON MAC selects the PON mux, which must not contain GPIO38."""
    by_handle = {integer(props['phandle']): path for path, props in nodes.items()
                 if 'phandle' in props}
    providers = {path for path, props in nodes.items()
                 if props.get('compatible') == EN7581_PINCTRL}
    frontend = nodes[XPON_FRONTEND]
    mac = nodes[XPON_MAC]
    tx = cells(frontend.get('tx-disable-gpios', b''))
    if len(tx) != 3 or tx[1:] != (38, 0) or by_handle.get(tx[0]) not in providers:
        raise ValueError('Wiro EN7572 requires active-high GPIO38 TX_DISABLE')

    for path, props in nodes.items():
        states = {name: value for name, value in props.items() if re.fullmatch(r'pinctrl-\d+', name)}
        gpios = {name: value for name, value in props.items() if name in ('gpio', 'gpios')
                 or name.endswith(('-gpio', '-gpios'))}
        if path != XPON_MAC and not (states and gpios):
            continue
        mux = set()
        pon_default = False
        for state, value in states.items():
            for handle in cells(value):
                config = by_handle[handle]
                provider = next((p for p in providers if config.startswith(p + '/')), None)
                if provider is None:
                    continue
                for child, cfg in nodes.items():
                    if child != config and not child.startswith(config + '/'):
                        continue
                    if 'function' not in cfg:
                        continue  # Pin configuration alone does not claim mux ownership.
                    for group in strings(cfg.get('groups', cfg.get('pins', b''))):
                        if group not in groups:
                            raise ValueError('Unknown EN7581 pinctrl group: ' + group)
                        mux.update((provider, pin) for pin in groups[group])
                        if (state == 'pinctrl-0' and provider == by_handle[tx[0]] and
                                cfg['function'] == b'pon\0' and group == 'pon'):
                            pon_default = True
        if path == XPON_MAC and not (pon_default and strings(mac.get('pinctrl-names', b''))[:1] == ['default']):
            raise ValueError('Wiro xPON MAC must select the PON mux by default')
        if path == XPON_MAC and any((by_handle[tx[0]], 51) == pin for pin in mux):
            raise ValueError('GPIO38 (pin 51) overlaps the PON pinctrl mux')
        for name, value in gpios.items():
            specifiers = cells(value)
            offset = 0
            while offset < len(specifiers):
                handle = specifiers[offset]
                offset += 1
                if not handle:  # Empty GPIO specifier.
                    continue
                provider = by_handle[handle]
                count = integer(nodes[provider]['#gpio-cells'])
                args = specifiers[offset:offset + count]
                offset += count
                if len(args) != count:
                    raise ValueError('Truncated GPIO specifier: ' + path + ':' + name)
                if provider not in providers:
                    continue
                ranges = cells(nodes[provider]['gpio-ranges'])
                # Wiro uses a numeric, same-controller GPIO-to-pin range.
                if len(ranges) != 4 or ranges[0] != handle:
                    raise ValueError('Unexpected EN7581 gpio-ranges')
                first_gpio, first_pin, size = ranges[1:]
                if count != 2 or not first_gpio <= args[0] < first_gpio + size:
                    raise ValueError('EN7581 GPIO outside gpio-ranges: ' + path + ':' + name)
                pin = first_pin + args[0] - first_gpio
                if (provider, pin) in mux:
                    raise ValueError(f'{path}:{name} GPIO{args[0]} (pin {pin}) overlaps pinctrl mux')


def board_contract(dtb, role, board='wiro,xg2010g'):
    nodes = fdt(dtb)
    if strings(nodes['/'].get('compatible', b''))[0] != board:
        raise ValueError('Wrong board compatible for '+role)
    chosen = nodes.get('/chosen', {})
    bootargs = text(chosen.get('bootargs', b''))
    if nodes.get('/pcm-spi@1fbc0000', {}).get('status') != b'disabled\0':
        raise ValueError('Unverified voice hardware enabled: /pcm-spi@1fbc0000')
    # Wiro enables PON at boot with the out-of-tree PON binding; lab boards keep the
    # legacy xPON placeholder nodes off.
    if board == 'wiro,xg2010g':
        for n in [XPON_MAC, '/soc/pcs@1fa08000', '/soc/ethernet@1fb50000/ethernet@2']:
            if nodes.get(n, {}).get('status') != b'okay\0':
                raise ValueError('xPON node not enabled: '+n)
    else:
        for n in ['/phy@1faf0000', '/xmac@1fb60000', '/soc/ethernet@1fb50000/ethernet@2']:
            if nodes.get(n, {}).get('status') != b'disabled\0':
                raise ValueError('Unexpected xPON node status: '+n)
    if role != 'normal':
        if board != 'wiro,xg2010g':
            # Lab RAM recovery DTB: NAND must be fully detached.
            if nodes.get(NAND, {}).get('status') != b'disabled\0':
                raise ValueError('RAM recovery must disable NAND')
            if 'rootdisk' in chosen or 'ubi.mtd=' in bootargs or 'root=' in bootargs:
                raise ValueError('RAM recovery must not attach persistent root')
            if any(n.startswith(NAND+'/partitions') for n in nodes):
                raise ValueError('RAM recovery exposes flash partitions')
        return
    if board != 'wiro,xg2010g':
        # Lab open-UBI normal image contract (read-only rootdisk).
        if 'root=/dev/fit0' not in bootargs.split() or 'ro' not in bootargs.split():
            raise ValueError('Missing read-only FIT root bootargs')
        if 'ubi.mtd=system' in bootargs or 'mtdblock' in bootargs:
            raise ValueError('Stock bootargs leaked into open-UBI image')
    else:
        # Wiro production contract: fitblk sets ROOT_DEV itself, so the
        # bootargs carry no root= and only request UBI auto-conversion.
        if 'root=' in bootargs.split() or 'ubi.mtd=' in bootargs or 'mtdblock' in bootargs:
            raise ValueError('Stock/root bootargs leaked into Wiro image')
        if 'ubi.fm_autoconvert=1' not in text(chosen.get('bootargs-append', b'')):
            raise ValueError('Missing ubi.fm_autoconvert bootargs-append')
    partitions = NAND+'/partitions'
    direct = {n:p for n,p in nodes.items() if n.rpartition('/')[0] == partitions}
    if {text(p.get('label',b'')) for p in direct.values()} != {'bl2','ubi'}:
        raise ValueError('Wrong flash layout')
    for name, props in direct.items():
        label = text(props['label'])
        expected_reg = (0, 0x20000) if label == 'bl2' else (0x20000, 0x1ffe0000)
        ro = 'read-only' in props
        if tuple(struct.unpack('>II',props['reg'])) != expected_reg:
            raise ValueError('Wrong flash partition '+label)
        # Wiro: bl2 read-only, ubi writable (sysupgrade writes volumes).
        # Lab: both read-only.
        if ro != (True if label == 'bl2' else board != 'wiro,xg2010g'):
            raise ValueError('Wrong read-only flag on '+label)
    if board == 'wiro,xg2010g':
        vols = {n.rpartition('/')[2]: p for n,p in nodes.items()
                if n.rpartition('/')[0] == partitions+'/partition@20000/volumes'}
        names = {text(p.get('volname',b'')) for p in vols.values()}
        if names != {'fip','ubootenv','ubootenv2','factory','fit'}:
            raise ValueError('Wrong UBI volume set')
        factory = partitions+'/partition@20000/volumes/ubi-volume-factory/nvmem-layout'
        cells = {n.rpartition('/')[2]: tuple(struct.unpack('>II',p['reg']))
                 for n,p in nodes.items() if n.rpartition('/')[0] == factory}
        if cells != {'pon-serial@d2':(0xd2,0xc),'pon-mac@6c':(0x6c,0x11),
                     'lan-mac@86':(0x86,0x11),'calibration@12000':(0x12000,0x200)}:
            raise ValueError('Wrong factory nvmem cells')
        frontend = nodes[XPON_FRONTEND]
        if (frontend.get('compatible') != b'airoha,en7572\0' or
            frontend.get('nvmem-cell-names') != b'calibration\0' or
            frontend.get('nvmem-cells') != nodes[factory+'/calibration@12000'].get('phandle')):
            raise ValueError('EN7572 must be bound to the factory calibration cell')
        if (nodes[XPON_MAC].get('nvmem-cell-names') != b'pon-serial\0' or
            nodes[XPON_MAC].get('nvmem-cells') != nodes[factory+'/pon-serial@d2'].get('phandle')):
            raise ValueError('xPON MAC must read the factory PON serial')
        for cell in ('pon-mac@6c','lan-mac@86'):
            if nodes[factory+'/'+cell].get('compatible') != b'mac-base\0':
                raise ValueError('Factory MAC cell is not mac-base')
    fits = [p for n,p in nodes.items() if n.startswith(partitions+'/') and p.get('volname') == b'fit\0']
    if len(fits) != 1 or fits[0].get('phandle') != chosen.get('rootdisk'):
        raise ValueError('rootdisk does not reference the UBI fit volume')

def check_fit(path, role='recovery', board='wiro,xg2010g'):
    data = path.read_bytes()
    nodes = fdt(data)
    confname = text(nodes.get('/configurations', {}).get('default', b''))
    conf = nodes.get('/configurations/'+confname)
    if not conf: raise ValueError('Default FIT configuration missing')
    selected = {}
    for prop in ['kernel','fdt','ramdisk','loadables']:
        for name in strings(conf.get(prop,b'')):
            p = nodes.get('/images/'+name)
            if p is None: raise ValueError('Dangling FIT configuration reference')
            kind = text(p.get('type',b''))
            if kind in selected: raise ValueError('Ambiguous FIT component')
            blob, offset = payload(data,p)
            verified = False
            for child,hp in nodes.items():
                if child.rpartition('/')[0] != '/images/'+name:
                    continue
                algo = text(hp.get('algo', b''))
                # mkits.sh defaults to sha1; the lab profiles pin sha256
                # explicitly. Verify whichever hash is present.
                fn = {'sha1':hashlib.sha1,'sha256':hashlib.sha256}.get(algo)
                if fn is None:
                    continue
                if fn(blob).digest() != hp.get('value'):
                    raise ValueError(algo+' mismatch: '+name)
                verified = True
            if not verified: raise ValueError('Missing SHA1/SHA256 hash: '+name)
            selected[kind] = {'props':p,'data':blob,'offset':offset}
    required = {'kernel','flat_dt','filesystem'} if role == 'normal' else {'kernel','flat_dt','ramdisk'}
    if set(selected) != required: raise ValueError('Wrong FIT component set')
    kp = selected['kernel']['props']
    if kp.get('arch') != b'arm64\0' or integer(kp.get('load',b'')) != 0x80200000 or integer(kp.get('entry',b'')) != 0x80200000:
        raise ValueError('Wrong ARM64 load/entry')
    kernel = decoded(selected['kernel']['data'],kp)
    if kernel[56:60] != b'ARM\x64': raise ValueError('Invalid ARM64 kernel image')
    board_contract(decoded(selected['flat_dt']['data'],selected['flat_dt']['props']),role,board)
    if role == 'normal':
        fs = selected['filesystem']
        if fs['offset'] is None or fs['offset'] % 4096 or len(fs['data']) % 4096:
            raise ValueError('FIT rootfs must use page-aligned external data')
        if fs['data'][:4] != b'hsqs': raise ValueError('FIT filesystem is not squashfs')
    return {'components_checked':len(selected),'algorithms':['sha1-or-sha256'],
            'authenticity_verified':False,'role':role,'board_contract':'passed',
            'image_types':sorted(selected)}, selected

PON_MODULES = {'airoha_xpon', 'airoha_en7572', 'airoha_pon_frontend_core'}
PON_FILES = ('usr/sbin/ponctl', 'usr/sbin/airoha-pond', 'etc/init.d/pon',
             'etc/init.d/airoha-pond', 'etc/config/pon', 'usr/sbin/pon-debug',
             'www/luci-static/resources/view/pon/status.js',
             'www/luci-static/resources/view/pon/config.js',
             'www/luci-static/resources/view/iptv/config.js',
             'usr/libexec/iptv-apply', 'etc/config/iptv', 'etc/init.d/iptv')
LEGACY_PON_FILES = ('usr/share/rpcd/ucode/xpon.agent', 'usr/sbin/xponctl',
                    'etc/init.d/xpon-laser', 'usr/sbin/xpon-enable',
                    'usr/libexec/wiro-iptv-apply', 'usr/libexec/wiro-pon-service')
# EN7572 MD32 images shipped by openwrt-pon-drivers (a different build
# than the XG2010G stock /etc/lddla/A60993.elf.*; the airoha-en7572 driver targets it).
EN7572_FIRMWARE = {
    'lib/firmware/airoha/en7572/A60993.elf.pm': (16384, '7a8926b4637f8b7220cf69f11c87f9d9f149cad756dafec9b0fa409cfb342d89'),
    'lib/firmware/airoha/en7572/A60993.elf.dm': (4096, '47fbdedacca6a861d02375dbec7d8cbd247e65d5260217b9ac286d9d5421713a'),
}


def check_pon_stack(root):
    """Airoha PON stack: autoloaded kmods, pinned EN7572 firmware, userspace."""
    loaded = set()
    for md in ('etc/modules.d', 'etc/modules-boot.d'):
        for path in (root/md).glob('*'):
            if not path.is_file():
                continue
            for line in path.read_text(errors='replace').splitlines():
                words = line.partition('#')[0].split()
                if words and Path(words[0]).name.split('.ko', 1)[0].replace('-', '_') in PON_MODULES:
                    loaded.add(Path(words[0]).name.split('.ko', 1)[0].replace('-', '_'))
    if loaded != PON_MODULES:
        raise ValueError('PON modules not auto-loaded: '+' '.join(sorted(PON_MODULES - loaded)))
    for name in PON_FILES:
        if not (root/name).is_file():
            raise ValueError('PON file missing from image: '+name)
    for name in LEGACY_PON_FILES:
        if (root/name).exists():
            raise ValueError('Superseded PON file still in image: '+name)
    for name, (limit, digest) in EN7572_FIRMWARE.items():
        data = (root/name).read_bytes()
        if not 0 < len(data) <= limit or len(data) % 4:
            raise ValueError('Invalid EN7572 firmware size: '+name)
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError('EN7572 firmware is not the pinned image: '+name)
    pon = (root/'etc/config/pon').read_text()
    if not re.search(r"^config xpon 'line0'$", pon, re.M) or "option device 'pon0'" not in pon:
        raise ValueError('Unexpected packaged /etc/config/pon')


PARITY_APPS = frozenset("""
    adguardhome advanced-reboot ddns diskman dockerman nikki openclash passwall
    poweroffdevice ttyd upnp wol
""".split())
PARITY_TRANSLATIONS = (PARITY_APPS - {'openclash'}) | {'quickstart', 'argon-config'}
PARITY_PACKAGES = ({f'luci-app-{name}' for name in PARITY_APPS} |
                   {f'luci-i18n-{name}-zh-cn' for name in PARITY_TRANSLATIONS} |
                   set("""adguardhome ddns-scripts ddns-scripts-services ddns-scripts-cloudflare
                       ddns-scripts-dnspod resolveip docker docker-compose dockerd containerd runc tini
                       luci-lib-docker luci-compat luci-lua-runtime luci-lib-jsonc
                       nikki mihomo-meta yq dnsmasq-full ruby ruby-yaml unzip geoview haproxy
                       shadowsocks-rust-sslocal shadowsocksr-libev-ssr-local shadowsocksr-libev-ssr-redir
                       sing-box xray-core v2ray-geoip v2ray-geosite coreutils-base64 coreutils-nohup
                       coreutils-timeout ipt2socks ipset ttyd miniupnpd-nftables etherwake blkid
                       swap-utils btrfs-progs luci-app-iptv luci-app-pon
                       airoha-ponctl airoha-pond kmod-airoha-xpon kmod-airoha-en7572""".split()))
PARITY_SERVICES = ('adguardhome', 'dockerd', 'openclash')
PARITY_THEMES = ('argon', 'bootstrap', 'bootstrap-dark', 'bootstrap-light')
PARITY_HINT = ('<p class="wiro-community" style="text-align:center;margin:1rem 0;line-height:1.6">'
               '本固件更新QQ群：<strong>1061612207</strong></p>')
ROOT_CREDENTIAL = 'etc/uci-defaults/49-wiro-root-credential'
DOCKERMAN_PACKAGE = 'luci-app-dockerman'
DOCKERMAN_VERSION = '0.5.13.20241008-r1'
DOCKERMAN_CONTROLLER = 'usr/lib/lua/luci/controller/dockerman.lua'
DOCKERMAN_JS_MENU = 'usr/share/luci/menu.d/luci-app-dockerman.json'


def check_parity_packages(names, source):
    missing = PARITY_PACKAGES - names
    if missing:
        raise ValueError(f'{source} missing parity packages: {", ".join(sorted(missing))}')
    unwanted = names & {'luci-app-xg2010g-access', 'dnsmasq', 'dnsmasq-dhcpv6'}
    if unwanted:
        raise ValueError(f'{source} contains excluded packages: {", ".join(sorted(unwanted))}')


def check_classic_dockerman(root, manifest_versions, apkdb):
    if manifest_versions.get(DOCKERMAN_PACKAGE) != DOCKERMAN_VERSION:
        raise ValueError(f'Wiro manifest must contain {DOCKERMAN_PACKAGE} {DOCKERMAN_VERSION}')
    versions = []
    for block in apkdb.split('\n\n'):
        fields = dict(line.split(':', 1) for line in block.splitlines()
                      if line.startswith(('P:', 'V:')))
        if fields.get('P') == DOCKERMAN_PACKAGE:
            versions.append(fields.get('V'))
    if versions != [DOCKERMAN_VERSION]:
        raise ValueError(f'Wiro APK database must contain {DOCKERMAN_PACKAGE} {DOCKERMAN_VERSION}')
    for name in (DOCKERMAN_CONTROLLER, 'usr/lib/lua/luci/docker.lua'):
        path = root/name
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError('Missing classic DockerMan Lua file: '+name)
    if (root/DOCKERMAN_JS_MENU).exists():
        raise ValueError('Unexpected master/JS DockerMan menu in image')
    return {'version': DOCKERMAN_VERSION, 'controller': DOCKERMAN_CONTROLLER}


def check_wiro_parity(root, manifest, apkdb):
    versions = {name: version for name, _, version in
                (line.partition(' - ') for line in manifest.read_text().splitlines() if line)}
    check_parity_packages(set(versions), 'Wiro manifest')
    check_parity_packages(set(re.findall(r'^P:(\S+)$', apkdb, re.M)), 'Wiro APK database')
    dockerman = check_classic_dockerman(root, versions, apkdb)
    for name in sorted(PARITY_TRANSLATIONS | {'openclash'}):
        catalog = root/'usr/lib/lua/luci/i18n'/f'{name}.zh-cn.lmo'
        if not catalog.is_file() or catalog.stat().st_size == 0:
            raise ValueError('Missing Simplified Chinese catalog: '+name)
    credential = root/ROOT_CREDENTIAL
    source = credential.read_text()
    guards = ["= 'wiro,xg2010g' ] || exit 0", 'count != 1 || !valid',
              '[ -z "$root_field" ] || exit 0', "sed -i 's|^root::|root:$5$"]
    positions = [source.find(guard) for guard in guards]
    if -1 in positions or positions != sorted(positions) or not credential.stat().st_mode & 0o111:
        raise ValueError('Root credential default lacks its board and empty-field guards')
    for theme in PARITY_THEMES:
        template = root/'usr/share/ucode/luci/template/themes'/theme/'sysauth.ut'
        text = template.read_text()
        if text.count(PARITY_HINT) != 1:
            raise ValueError('Missing or duplicated login hint: '+theme)
        button = text.find('type="submit"' if theme == 'argon' else 'cbi-button-positive important')
        if button < 0 or text.find(PARITY_HINT) > button:
            raise ValueError('Login hint must sit above the login button: '+theme)
    for service in PARITY_SERVICES:
        if not (root/'etc/init.d'/service).is_file():
            raise ValueError('Missing service init script: '+service)
        if list((root/'etc/rc.d').glob('S[0-9][0-9]'+service)):
            raise ValueError('Unexpected service enabled at boot: '+service)
    services = (root/'etc/uci-defaults/zz-wiro-services').read_text()
    if 'if [ ! -s ' not in services or '/etc/init.d/adguardhome disable' not in services:
        raise ValueError('Missing unconfigured AdGuard Home fallback')
    if not re.search(r"^\s*option enable '0'\s*$", (root/'etc/config/openclash').read_text(), re.M):
        raise ValueError('OpenClash configuration must default to disabled')
    if any(p.is_file() for p in (root/'etc/openclash/core').rglob('*')):
        raise ValueError('Unexpected OpenClash core in image')
    repos = root/'etc/apk/repositories.d'
    base = 'https://downloads.openwrt.org/snapshots/'
    official = {base+'targets/airoha/an7581/packages/packages.adb'} | {
        base+f'packages/aarch64_cortex-a53/{feed}/packages.adb'
        for feed in ('base', 'luci', 'packages', 'routing', 'telephony', 'video')}
    urls = {line for line in (repos/'distfeeds.list').read_text().splitlines()
            if line.strip() and not line.lstrip().startswith('#')}
    if not urls or urls - official:
        raise ValueError('Unexpected APK distfeeds URL')
    if (repos/'compat.list').read_text().strip() != 'https://istore.istoreos.com/repo-apk/all/compat/packages.adb' or not (
            root/'etc/apk/keys/istore.pem').is_file():
        raise ValueError('Missing iStore compat repository or APK key')
    return {'manifest': manifest.name, 'packages_checked': len(PARITY_PACKAGES),
            'catalogs': sorted(PARITY_TRANSLATIONS | {'openclash'}),
            'dockerman': dockerman,
            'login_themes': list(PARITY_THEMES), 'boot_disabled': list(PARITY_SERVICES),
            'dnsmasq_provider': 'dnsmasq-full', 'clash_core_shipped': False,
            'lab_access_app_shipped': False, 'istore_compat_and_key': True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    images = ROOT/'bin/targets/airoha/an7581'
    normal = list(images.glob('*'+PROFILE+'-squashfs-sysupgrade.itb'))
    recovery = list(images.glob('*'+PROFILE+'-initramfs-recovery.itb'))
    if len(normal)!=1 or len(recovery)!=1: raise ValueError('Require one normal and one RAM recovery FIT')
    manifest = normal[0].with_name(normal[0].name.removesuffix('-squashfs-sysupgrade.itb')+'.manifest')
    info,parts = check_fit(normal[0],'normal')
    recovery_info,recovery_parts = check_fit(recovery[0],'recovery')
    fit_nodes = fdt(normal[0].read_bytes())
    kernels = [p for p in (ROOT/'build_dir').glob('target-*/linux-airoha_an7581/linux-*') if (p/'.config').is_file()]
    if len(kernels)!=1: raise ValueError('Ambiguous prepared kernel')
    pinctrl = kernels[0]/'drivers/pinctrl/airoha/pinctrl-airoha.c'
    groups = en7581_mux_groups(pinctrl.read_text())
    normal_dtb, recovery_dtb = (decoded(p['flat_dt']['data'], p['flat_dt']['props'])
                                for p in (parts, recovery_parts))
    for dtb_blob in (normal_dtb, recovery_dtb):
        check_wiro_pinctrl(fdt(dtb_blob), groups)
    cfg = (kernels[0]/'.config').read_text().splitlines()
    for symbol in ['BRIDGE','BRIDGE_VLAN_FILTERING','BRIDGE_IGMP_SNOOPING','VLAN_8021Q',
                   'IP_MULTICAST','IP_MROUTE','AIR_EN8811H_PHY','MTD_UBI','MTD_UBI_BLOCK','UIMAGE_FIT_BLK',
                   'NET_AIROHA','NET_AIROHA_NPU','NET_DSA_MT7530','PCS_AIROHA_AN7581',
                   'REALTEK_PHY','NET_DSA_TAG_MTK']:
        if not any('CONFIG_'+symbol+'='+v in cfg for v in ['y','m']):
            raise ValueError('Missing effective kernel capability: '+symbol)
    with tempfile.TemporaryDirectory(prefix='fit-rootfs-',dir=args.output) as tmp:
        tmp = Path(tmp)
        squash = tmp/'rootfs.squashfs'
        squash.write_bytes(parts['filesystem']['data'])
        root = tmp/'root'
        subprocess.run([str(ROOT/'staging_dir/host/bin/unsquashfs4'),'-processors','4','-no-progress',
                        '-d',str(root),str(squash)],check=True)
        required = ['etc/openwrt_release','etc/init.d/uhttpd','usr/sbin/fitblk',
                    'lib/upgrade/platform.sh','lib/upgrade/fit.sh',
                    'etc/board.d/01_leds','etc/board.d/02_network','etc/board.d/05_compat-version',
                    'etc/uci-defaults/30_uboot-envtools','lib/preinit/04_wiro_netdev_names',
                    'usr/share/ucode/luci/template/themes/argon/sysauth.ut',
                    'usr/share/luci/menu.d/luci-app-argon-config.json',
                    'etc/config/istore','etc/init.d/istore','etc/init.d/tasks','usr/libexec/taskd',
                    'etc/init.d/quickstart','usr/sbin/quickstart',
                    'www/luci-static/istorex/index.js',
                    'etc/uci-defaults/99-wiro-brand',
                    'usr/sbin/i2cdump','usr/sbin/i2cdetect']
        for name in required:
            if not (root/name).exists(): raise ValueError('Required rootfs file missing: '+name)
        apkdb = root/'lib/apk/db/installed'
        if not apkdb.is_file(): raise ValueError('apk installed database missing')
        apkdb_text = apkdb.read_text(errors='replace')
        parity = check_wiro_parity(root, manifest, apkdb_text)
        envdef = (root/'etc/uci-defaults/30_uboot-envtools').read_text()
        wiro_env = envdef.split('wiro,xg2010g)',1)[1].split(';;',1)[0] if 'wiro,xg2010g)' in envdef else None
        if wiro_env is None or 'ubootenv_add' in wiro_env:
            raise ValueError('wiro,xg2010g must not get a writable U-Boot env config')
        if 'Wiro' not in (root/'etc/banner').read_text():
            raise ValueError('Banner is not Wiro-branded')
        release = (root/'etc/openwrt_release').read_text()
        if 'Wiro iStore' not in release or "DISTRIB_RELEASE='1.2'" not in release:
            raise ValueError('Wrong firmware identity')
        modules = [p.name for p in (root/'lib/modules').rglob('*.ko*')]
        for mod in ['air_en8811h','realtek','gpio-button-hotplug',
                    'airoha-xpon','airoha-en7572','airoha-pon-frontend-core']:
            if not any(n.startswith(mod+'.ko') for n in modules): raise ValueError('Module not packaged: '+mod)
        check_pon_stack(root)
        # The shipped DT enables PON at boot with the out-of-tree PON binding; GPIO38
        # stays outside the PON mux and under EN7572 control.
        enabled = fdt(normal_dtb)
        check_wiro_pinctrl(enabled, groups)
        if enabled[XPON_MAC].get('status') != b'okay\0':
            raise ValueError('Shipped DT does not enable the xPON MAC')
        # airoha_eth/airoha_npu/mt7530 are built-in (=y): they must be listed
        # in modules.builtin instead of shipping as .ko files.
        builtin = '\n'.join(p.read_text() for p in (root/'lib/modules').rglob('modules.builtin'))
        for blob in [('airoha-eth','airoha_eth'),('airoha_npu',),('mt7530',)]:
            if not any(v in builtin for v in blob):
                raise ValueError('Built-in kernel component missing: '+blob[0])
        for p in root.rglob('*'):
            if p.name in {'wpad','hostapd'} or 'mt7996' in p.name.lower() or 'xr1710g' in p.name.lower():
                raise ValueError('Sibling/Wi-Fi file leaked into rootfs')
        upgrade = (root/'lib/upgrade/platform.sh').read_text()
        for token in ['wiro_flash_layout_ok','wiro_boot_chain_ok','wiro_image_ok',
                      'wiro_space_ok','wiro_verify_written','wiro_do_upgrade','nand_do_flash_file',
                      'fit_check_image','wiro,xg2010g','gemtek,xg2010g-openubi-lab']:
            if token not in upgrade:
                raise ValueError('Upgrade policy incomplete: '+token)
        if 'mtd write' in upgrade:
            raise ValueError('Raw mtd write leaked into upgrade policy')
    # Metadata gate: exactly wiro,xg2010g at compat 1.0 (mirror of the
    # sysupgrade-time gate in platform.sh).
    import tempfile as _tf
    with _tf.NamedTemporaryFile(prefix='wiro-meta-') as mf:
        subprocess.run([str(ROOT/'staging_dir/host/bin/fwtool'),'-q','-i',mf.name,str(normal[0])],check=True)
        meta = json.loads(Path(mf.name).read_text())
    if meta.get('supported_devices') != ['wiro,xg2010g'] or meta.get('compat_version') != '1.0':
        raise ValueError('Wrong image metadata: '+json.dumps(meta)[:300])
    # Rescue-U-Boot acceptance rules (uboot net/lwip/httpd validate_firmware_fit):
    # valid FIT structure, all hashes verify, a default configuration, a
    # root-filesystem loadable and an fdt whose FIRST compatible string must
    # be present in the boot chain's board compatible list.
    uboot_wiro_set = {'wiro,xg2010g','airoha,an7581','airoha,en7581'}
    foreign_set = {'gemtek,xg2010g','gemtek,xg2010g-ubi','airoha,an7581','airoha,en7581'}
    dtb = fdt(decoded(parts['flat_dt']['data'], parts['flat_dt']['props']))
    first = strings(dtb['/']['compatible'])[0]
    # PON in the shipped DT: xpon_mac, the PON PCS and
    # the gdm2 data path are enabled; the MAC references the EN7572 and gdm2.
    for node in (XPON_MAC, '/soc/ethernet@1fb50000/ethernet@2', '/soc/pcs@1fa08000'):
        st = dtb.get(node, {}).get('status')
        if st != b'okay\x00':
            raise ValueError('xPON node %s not enabled: %r' % (node, st))
    gdm2 = dtb.get('/soc/ethernet@1fb50000/ethernet@2', {})
    if 'airoha,pon-data-path' not in gdm2:
        raise ValueError('gdm2 must be the PON data path')
    mac = dtb.get(XPON_MAC, {})
    if (dtb.get(XPON_FRONTEND, {}).get('phandle') is None or
            mac.get('optical-front-end') != dtb[XPON_FRONTEND]['phandle'] or
            mac.get('data-path') != gdm2.get('phandle')):
        raise ValueError('xPON MAC must reference the EN7572 front end and gdm2')
    if 'pcs-handle' in gdm2:
        raise ValueError('gdm2 must not carry a pcs-handle in the PON port')
    if first not in uboot_wiro_set:
        raise ValueError('Wiro rescue U-Boot would refuse this firmware: '+first)
    if first in foreign_set:
        raise ValueError('Firmware identity overlaps a foreign boot chain: '+first)
    result = {'status':'offline-fit-image-verified-wiro','hardware_verified':False,
              'flash_authorized':False,'normal_fit':info,'recovery_fit':recovery_info,
              'rootfs_offset':parts['filesystem']['offset'],'modules_count':len(modules),
              'ubi_partition_read_only':False,'overlay_persistence_supported':True,
              'upgrade_gates':['flash-layout','boot-chain+identity','image-fit+metadata',
                               'space-preflight','post-write-verify'],
              'foreign_boot_chains_rejected':[first not in foreign_set],
              'wiro_pinctrl_gpio_ownership':'passed (normal, recovery, boot-enabled xPON)',
              'parity':parity,'metadata':meta}
    (args.output/'image-verification.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result,indent=2))

if __name__ == '__main__':
    main()
