#!/usr/bin/env python3
"""Build the host-side real uci binary used by the offline IPTV tests.

The Wiro IPTV tests refuse emulators: the first real-machine bug
(anonymous-section addressing in `uci show` output) was invisible to the
python uci shim.  This script materialises the REAL uci from the exact
sources the firmware image uses:

* uci and libubox versions and tarball digests are parsed from
  package/system/uci/Makefile and package/libs/libubox/Makefile
  (PKG_SOURCE_VERSION / PKG_MIRROR_HASH) - single source of truth,
* the dl/ tarballs are verified against those digests before extraction,
* libubox is built with cmake (BUILD_LUA=OFF, BUILD_EXAMPLES=OFF) and
  uci with -DBUILD_LUA=OFF -DBUILD_STATIC=ON, giving a static binary
  with no runtime library dependencies.

Output (fixed path): <HOST_UCI_DIR>/bin/uci plus bin/.stamp recording
{package: {version, sha256}}.  A rebuild only happens when the stamp no
longer matches the package Makefiles (or --force / a missing binary).

Usage: python3 -I project/scripts/host_uci.py [--force]
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
HOST_DIR = Path(os.environ.get('HOST_UCI_DIR', ROOT.parent / 'xg2010g-uci-host'))

PACKAGES = {
    'uci': ROOT / 'package/system/uci/Makefile',
    'libubox': ROOT / 'package/libs/libubox/Makefile',
}


def parse_makefile(path):
    text = path.read_text()
    def field(name):
        found = re.search(r'^%s[:?+]?=\s*(\S+)' % re.escape(name), text, re.M)
        if not found:
            raise SystemExit('host_uci: %s missing in %s' % (name, path))
        return found.group(1)
    return {'version': field('PKG_SOURCE_VERSION'),
            'hash': field('PKG_MIRROR_HASH')}


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def find_zstd():
    candidates = [Path(os.environ.get('ZSTD', '')),
                  ROOT / 'staging_dir/host/bin/zstd']
    for candidate in candidates:
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return candidate
    found = shutil.which('zstd')
    if found:
        return Path(found)
    raise SystemExit('host_uci: no zstd binary (set ZSTD=... or build '
                     'staging_dir/host/bin/zstd)')


def run(cmd, **kwargs):
    result = subprocess.run([str(c) for c in cmd], **kwargs)
    if result.returncode:
        raise SystemExit('host_uci: command failed (%d): %s'
                         % (result.returncode, ' '.join(str(c) for c in cmd)))
    return result


def extract(name, meta, zstd, target):
    matches = sorted((ROOT / 'dl').glob('%s-*~%s.tar.zst'
                                        % (name, meta['version'][:8])))
    if len(matches) != 1:
        raise SystemExit('host_uci: expected exactly one dl/ tarball for %s '
                         'version %s, found %s' % (name, meta['version'], matches))
    tarball = matches[0]
    digest = sha256(tarball)
    if digest != meta['hash']:
        raise SystemExit('host_uci: %s digest mismatch: %s has %s, Makefile '
                         'locks %s' % (name, tarball, digest, meta['hash']))
    if target.exists():
        shutil.rmtree(target)
    tmp = target.with_name(target.name + '.extract')
    if tmp.exists():
        shutil.rmtree(tmp)
    tmp.mkdir(parents=True)
    with tarball.open('rb') as stream:
        unpack = subprocess.run([str(zstd), '-dc'], stdin=stream,
                                stdout=subprocess.PIPE)
    if unpack.returncode:
        raise SystemExit('host_uci: zstd failed for %s' % tarball)
    run(['tar', '-x', '-C', str(tmp)], input=unpack.stdout)
    inner = [item for item in tmp.iterdir() if item.is_dir()]
    if len(inner) != 1:
        raise SystemExit('host_uci: unexpected tarball layout for %s' % name)
    inner[0].rename(target)
    shutil.rmtree(tmp)
    return digest


def cmake_configure(source, build, prefix, extra, env=None):
    build.mkdir(parents=True, exist_ok=True)
    run(['cmake', '-S', source, '-B', build,
         '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_INSTALL_PREFIX=' + str(prefix)]
        + extra, env=env)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--force', action='store_true',
                        help='rebuild even when the stamp matches')
    args = parser.parse_args()

    metas = {name: parse_makefile(path) for name, path in PACKAGES.items()}
    stamp_path = HOST_DIR / 'bin/.stamp'
    binary = HOST_DIR / 'bin/uci'
    stamp = {name: {'version': meta['version'], 'sha256': meta['hash']}
             for name, meta in metas.items()}
    if (not args.force and binary.is_file() and os.access(binary, os.X_OK)
            and stamp_path.is_file()
            and json.loads(stamp_path.read_text()) == stamp):
        print('host uci up to date:', binary)
        return

    zstd = find_zstd()
    src = HOST_DIR / 'src'
    build = HOST_DIR / 'build'
    stage = HOST_DIR / ('stage-uci-%s-libubox-%s'
                        % (metas['uci']['version'][:12], metas['libubox']['version'][:12]))
    src.mkdir(parents=True, exist_ok=True)
    build.mkdir(parents=True, exist_ok=True)
    if stage.exists():
        shutil.rmtree(stage)

    # libubox: the json-c pkg-config requirement is satisfied either by the
    # system or by the tree's own host staging dir.
    env = dict(os.environ)
    if subprocess.run(['pkg-config', '--exists', 'json-c']).returncode:
        host_pc = ROOT / 'staging_dir/host/lib/pkgconfig'
        if not (host_pc / 'json-c.pc').is_file():
            raise SystemExit('host_uci: json-c pkg-config neither on the '
                             'system nor in staging_dir/host; build it with: '
                             'make package/libs/libjson-c/host/compile '
                             '(or install libjson-c-dev)')
        env['PKG_CONFIG_PATH'] = str(host_pc) + os.pathsep + env.get('PKG_CONFIG_PATH', '')

    libubox_src = src / ('libubox-%s' % metas['libubox']['version'])
    uci_src = src / ('uci-%s' % metas['uci']['version'])
    extract('libubox', metas['libubox'], zstd, libubox_src)
    extract('uci', metas['uci'], zstd, uci_src)

    cmake_configure(libubox_src, build / 'libubox', stage,
                    ['-DBUILD_LUA=OFF', '-DBUILD_EXAMPLES=OFF'], env=env)
    run(['cmake', '--build', build / 'libubox', '--', '-j%d' % (os.cpu_count() or 2)],
        env=env)
    run(['cmake', '--install', build / 'libubox'], env=env)

    cmake_configure(uci_src, build / 'uci', stage,
                    ['-DBUILD_LUA=OFF', '-DBUILD_STATIC=ON',
                     '-DCMAKE_PREFIX_PATH=' + str(stage)], env=env)
    run(['cmake', '--build', build / 'uci', '--', '-j%d' % (os.cpu_count() or 2)],
        env=env)
    run(['cmake', '--install', build / 'uci'], env=env)

    out = HOST_DIR / 'bin'
    out.mkdir(parents=True, exist_ok=True)
    installed = stage / 'bin/uci'
    if not installed.is_file():
        raise SystemExit('host_uci: uci binary not produced at %s' % installed)
    shutil.copy2(installed, binary)
    os.chmod(binary, 0o755)
    stamp_path.write_text(json.dumps(stamp, indent=2, sort_keys=True) + '\n')
    print('host uci built:', binary)
    print('  uci     %s (tarball sha256 %s)' % (metas['uci']['version'], metas['uci']['hash']))
    print('  libubox %s (tarball sha256 %s)' % (metas['libubox']['version'], metas['libubox']['hash']))


if __name__ == '__main__':
    main()
