#!/usr/bin/env python3
"""Offline check: every enabled node in the Wiro board DT must be matched by
a driver (or an explicitly justified framework binding) in the firmware
kernel = upstream 6.18.53 + this tree's committed patch sets.

Needs the prepared kernel tree produced by `make target/linux/prepare`
(build_dir/target-aarch64_cortex-a53_musl/linux-airoha_an7581/linux-6.18.53).
Never contacts a device. Writes dts-driver-report.txt and exits non-zero on
any unresolved enabled node, including the boot-enabled xPON nodes.
"""
import argparse
import importlib.util
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DTS = ROOT / 'target/linux/airoha/dts/an7581-gemtek-xg2010g-wiro.dts'
FORK_INCLUDE = ROOT / 'sources/airoha-kernel/include'
XPON_NODES = {
    '/soc/ethernet@1fb64000': 'airoha,an7581-xpon-mac',
    '/soc/i2c0@1fbf8000/optical-front-end@50': 'airoha,en7572',
    '/soc/pcs@1fa08000': 'airoha,an7581-pcs-pon',
    '/soc/ethernet@1fb50000/ethernet@2': 'airoha,eth-mac',
}
# Out-of-tree PON drivers build against the same kernel.
OOT_DRIVERS = ROOT / 'package/airoha-pon/openwrt-pon-drivers'
KERNEL_DIR = ROOT / ('build_dir/target-aarch64_cortex-a53_musl/'
                     'linux-airoha_an7581/linux-6.18.53')
DTS_INCLUDES = [
    'dt-bindings/interrupt-controller/irq.h',
    'dt-bindings/interrupt-controller/arm-gic.h',
    'dt-bindings/clock/en7523-clk.h',
    'dt-bindings/phy/phy.h',
    'dt-bindings/phy/airoha,an7581-usb-phy.h',
    'dt-bindings/soc/airoha,scu-ssr.h',
    'dt-bindings/reset/airoha,en7581-reset.h',
    'dt-bindings/leds/common.h',
    'dt-bindings/thermal/thermal.h',
    'dt-bindings/gpio/gpio.h',
    'dt-bindings/input/input.h',
]

# Compatibles that are matched by core frameworks rather than a driver
# of_match_table entry. Every entry carries its justification; adding to
# this list weakens the gate and must be reviewed.
FRAMEWORK_COMPATIBLES = {
    'wiro,xg2010g': 'board/machine compatible consumed by user space and the boot chain, not a device driver',
    'airoha,an7581': 'SoC fallback of the machine compatible list',
    'airoha,en7581': 'SoC fallback of the machine compatible list',
    'ethernet-phy-ieee802.3-c45': 'generic C45 MDIO PHY binding handled by of_mdio/phylib',
    'ethernet-phy-ieee802.3-c22': 'generic C22 MDIO PHY binding handled by of_mdio/phylib',
    'fixed-partitions': 'fixed MTD partition parser binding (ofpart)',
    'linux,ubi': 'UBI attach-by-compatible handled by the MTD/UBI glue layer',
    'fixed-layout': 'fixed nvmem layout handled by the nvmem core',
    'mac-base': 'nvmem mac-base cell post-processing (drivers/nvmem/core.c)',
    'operating-points-v2': 'cpufreq OPP framework binding',
    'cache': 'cache hierarchy description consumed by arch code',
    'arm,cortex-a53': 'CPU node description consumed by arch code',
    'simple-bus': 'bus node populated by of_platform (drivers/of)',
    'airoha,eth-mac': 'GDM child node parsed by drivers/net/ethernet/airoha/airoha_eth.c (of_device_is_compatible)',
    'airoha,eth-port': 'per-netdev GDM child parsed by drivers/net/ethernet/airoha/airoha_eth.c (of_device_is_compatible)',
}

def sh(args, **kw):
    return subprocess.run([str(a) for a in args], text=True,
                          capture_output=True, **kw)

def load_fdt():
    spec = importlib.util.spec_from_file_location(
        'xr_image_verify', ROOT / 'project/scripts/verify_images.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

HARVEST_PATTERN = (r'\.compatible[[:space:]]*=[[:space:]]*"[^"]+"'
                   r'|(IRQCHIP|CLOCK|TIMER_OF|EARLYCON)_DECLARE\([[:space:]]*[a-zA-Z0-9_]+,[[:space:]]*"[^"]+"'
                   r'|of_device_is_compatible\([[:space:]]*[a-zA-Z0-9_>-]+,[[:space:]]*"[^"]+"')

def harvest_driver_compatibles(kernel):
    """Compatible strings referenced by kernel C sources: of_match tables,
    IRQCHIP/TIMER/CLOCK declare macros and explicit of_device_is_compatible
    child scans (airoha eth-mac/eth-port/soe, syscon)."""
    out = sh(['grep', '-RhoI', '--include=*.c', '-E', HARVEST_PATTERN,
              kernel / 'drivers', kernel / 'kernel', kernel / 'net',
              kernel / 'sound', kernel / 'arch', kernel / 'firmware', OOT_DRIVERS])
    found = set(re.findall(r'"([a-zA-Z0-9][^"]*)"', out.stdout))
    found.discard('')
    if len(found) < 2000:
        raise RuntimeError('Driver compatible harvest implausibly small: %d' % len(found))
    return found

def phy_id_matches(kernel, compat):
    m = re.fullmatch(r'ethernet-phy-id([0-9a-f]{4})\.([0-9a-f]{4})', compat)
    if not m:
        return None
    phy_id = '0x' + m.group(1) + m.group(2)
    out = sh(['grep', '-rl', phy_id, '--include=*.c', kernel / 'drivers/net/phy'])
    if out.returncode == 0:
        files = sorted(str(Path(p).relative_to(kernel))
                       for p in out.stdout.split() if p.endswith('.c'))
        if files:
            return 'PHY id %s -> %s' % (phy_id, ', '.join(files[:3]))
    return None

def spinand_matches(kernel, model):
    out = sh(['grep', '-rl', 'SPINAND_INFO("%s"' % model,
              '--include=*.c', kernel / 'drivers/mtd/nand/spi'])
    if out.returncode == 0 and out.stdout.strip():
        return 'SPI NAND id table -> ' + out.stdout.strip().splitlines()[0]
    return None

def enabled(node_props, parent_enabled):
    status = node_props.get('status')
    if status is None:
        return parent_enabled
    return status.rstrip(b'\0') == b'okay' and parent_enabled

def walk(nodes, path='/'):
    """Yield (path, props) for every node in the flat dict."""
    for name in sorted(nodes):
        yield name, nodes[name]

def check_xpon_nodes(nodes, compatibles):
    """Require exact bindings on the boot-enabled xPON nodes, not fallbacks."""
    for path, compatible in XPON_NODES.items():
        props = nodes.get(path, {})
        # An absent status means enabled (the EN7572 I2C child carries none).
        if (props.get('status', b'okay' + bytes(1)) != b'okay' + bytes(1) or
                props.get('compatible') != compatible.encode() + bytes(1)):
            raise ValueError(f'{path}: expected {compatible} with status okay')
        if compatible not in compatibles and compatible not in FRAMEWORK_COMPATIBLES:
            raise ValueError(f'{path}: xPON binding {compatible} has no driver in prepared kernel')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--kernel', type=Path, default=KERNEL_DIR)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    kernel = args.kernel
    prepared = any(kernel.glob('.prepared*'))
    if not (kernel / 'Makefile').is_file() or not prepared:
        raise SystemExit('Prepared kernel tree missing; run make target/linux/prepare first')
    version = re.search(r'^VERSION = (\d+)\nPATCHLEVEL = (\d+)\nSUBLEVEL = (\d+)',
                        (kernel / 'Makefile').read_text(), re.M)
    if not version or '.'.join(version.groups()) != '6.18.53':
        raise SystemExit('Prepared kernel is not 6.18.53')

    # 1. Compile the board DTS against the prepared kernel's own include
    #    path (the authoritative headers the firmware build will use).
    with tempfile.TemporaryDirectory(prefix='wiro-ddc-') as tmp:
        dtb = Path(tmp) / 'wiro.dtb'
        pp = sh(['cpp', '-nostdinc', '-undef', '-D__DTS__', '-x',
                 'assembler-with-cpp', '-I', ROOT / 'target/linux/airoha/dts',
                 '-I', kernel / 'include', DTS])
        if pp.returncode:
            raise SystemExit('cpp failed:\n' + pp.stderr)
        dt = sh(['dtc', '-@', '-I', 'dts', '-O', 'dtb', '-o', dtb, '-'], input=pp.stdout)
        if dt.returncode:
            raise SystemExit('dtc failed:\n' + dt.stderr)
        mod = load_fdt()
        nodes = mod.fdt(dtb.read_bytes())
        decompiled = sh(['dtc', '-I', 'dtb', '-O', 'dts', dtb]).stdout

        # 2. The unittest suite preprocesses with the pinned fork submodule
        #    headers; refuse to let that drift from the real kernel headers.
        header_notes = []
        for header in DTS_INCLUDES:
            fork_h = FORK_INCLUDE / header
            real_h = kernel / 'include' / header
            if not fork_h.is_file() or not real_h.is_file():
                header_notes.append(('MISSING', header))
            elif fork_h.read_bytes() == real_h.read_bytes():
                header_notes.append(('same', header))
            else:
                # The fork may carry extra unused defines; the check below
                # only tolerates additions, never different values.
                fork_text, real_text = fork_h.read_text(), real_h.read_text()
                ok = all(line in fork_text for line in real_text.splitlines())
                header_notes.append(('superset-ok' if ok else 'DIFFERS', header))
        bad_headers = [h for s, h in header_notes if s not in ('same', 'superset-ok')]

        # 3. Map every enabled node compatible to a driver.
        compatibles = harvest_driver_compatibles(kernel)
        try:
            check_xpon_nodes(nodes, compatibles)
            overlay_verdict = 'PASS: boot-enabled xPON nodes have matching kernel/PON driver bindings'
        except ValueError as error:
            overlay_verdict = f'FAIL: boot-enabled xPON nodes: {error}'
        parent_of = {name: (name.rpartition('/')[0] or '/') for name in nodes}
        state = {'/': True}  # root is always enabled

        def is_enabled(name):
            if name == '/':
                return True
            if name in state:
                return state[name]
            props = nodes[name]
            status = props.get('status')
            parent_ok = is_enabled(parent_of[name])
            ok = parent_ok and (status is None or status.rstrip(b'\0') == b'okay')
            state[name] = ok
            return ok

        rows, failures = [], []
        for name, props in walk(nodes):
            comp = props.get('compatible')
            if comp is None:
                continue
            strings = [s.decode() for s in comp.rstrip(b'\0').split(b'\0') if s]
            on = is_enabled(name)
            verdicts = []
            for c in strings:
                if c in FRAMEWORK_COMPATIBLES:
                    verdicts.append((c, 'framework: ' + FRAMEWORK_COMPATIBLES[c]))
                elif c in compatibles:
                    verdicts.append((c, 'driver of_match_table'))
                else:
                    hit = phy_id_matches(kernel, c)
                    if hit is None and c.startswith('winbond,'):
                        hit = spinand_matches(kernel, c.split(',', 1)[1].upper())
                    if hit is None and c == 'spi-nand':
                        hit = 'generic SPI NAND protocol driver (drivers/mtd/nand/spi)'
                    verdicts.append((c, hit or 'NO MATCH IN KERNEL'))
            for c, verdict in verdicts:
                rows.append((name, on, c, verdict))
            # A node binds when ANY of its compatible strings matches
            # (fallback strings exist exactly for that). Enabled nodes
            # must have at least one non-failing match; failures list the
            # specific unmatched strings for the report.
            if on and all(v == 'NO MATCH IN KERNEL' for _, v in verdicts):
                failures.append((name, ','.join(strings)))
            elif on:
                for c, v in verdicts:
                    if v == 'NO MATCH IN KERNEL':
                        rows.append((name, on, c, 'unmatched fallback (node bound via another compatible)'))

    lines = []
    lines.append('Wiro XG2010G DTS <-> 6.18.53+patches driver match report')
    lines.append('kernel: %s' % kernel)
    lines.append('board:  %s' % DTS)
    lines.append('')
    lines.append('== header fidelity (unittest include vs prepared kernel) ==')
    for status, header in header_notes:
        lines.append('  %-10s %s' % (status, header))
    lines.append('')
    lines.append('== enabled nodes ==')
    for name, on, c, verdict in rows:
        if on:
            lines.append('  %-58s %-34s %s' % (name, c, verdict))
    lines.append('')
    lines.append('== disabled nodes (no driver match required) ==')
    for name, on, c, verdict in rows:
        if not on:
            lines.append('  %-58s %-34s %s' % (name, c, verdict))
    lines.append('')
    lines.append(overlay_verdict)
    if bad_headers:
        lines.append('FAIL: dt-bindings headers differ from the prepared kernel: '
                     + ', '.join(bad_headers))
    lines.append('note: soe/aNode bindings whose driver CONFIG is off do not probe; see kernel .config')
    if failures:
        lines.append('FAIL: enabled nodes without kernel driver match:')
        for name, c in failures:
            lines.append('  %s: %s' % (name, c))
    else:
        lines.append('PASS: every enabled node compatible is matched '
                     '(%d compatibles checked, %d framework bindings)' %
                     (len(rows), sum(1 for r in rows if r[3].startswith('framework'))))
    report = args.output / 'dts-driver-report.txt'
    report.write_text('\n'.join(lines) + '\n')
    (args.output / 'wiro-decompiled.dts').write_text(decompiled)
    print('\n'.join(lines[-12:]))
    print('report: %s' % report)
    if failures or bad_headers or overlay_verdict.startswith('FAIL:'):
        sys.exit(1)

if __name__ == '__main__':
    main()
