#!/usr/bin/env python3
"""Manage XG2010G's pinned local inputs; never update a source implicitly.

Kernel source model (wiro-istore-k1710): the firmware kernel is upstream
Linux 6.18.53 taken from the committed tarball digest plus this tree's
committed OpenWrt patch sets -- the same inputs validated on the XR1710G
product. The git submodule sources/airoha-kernel (Sirherobrine23 fork) is
kept pinned as a reference for the future xPON port but is not a build
input anymore.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
LOCK = ROOT / 'project/source-lock.json'

KERNEL_PATCHVER = '6.18'
KERNEL_VERSION = '6.18.53'
KERNEL_TARBALL = 'linux-6.18.53.tar.xz'
KERNEL_URL = 'https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.53.tar.xz'
# Patch sets that turn the pristine tarball into the firmware kernel.
KERNEL_PATCH_SETS = [
    'target/linux/generic/backport-6.18',
    'target/linux/generic/pending-6.18',
    'target/linux/generic/hack-6.18',
    'target/linux/airoha/patches-6.18',
]
KERNEL_CONFIG_FILES = [
    'target/linux/generic/kernel-6.18',
    'target/linux/generic/config-6.18',
    'target/linux/airoha/config-6.18',
    'target/linux/airoha/an7581/config-6.18',
]

def run(*args, cwd=ROOT, capture=False):
    result = subprocess.run(args, cwd=cwd, check=True, text=True,
                            stdout=subprocess.PIPE if capture else None)
    return result.stdout.strip() if capture else None

def git(path, *args):
    return run('git', '-C', str(path), *args, capture=True)

def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()

def manifest(path):
    """Stable digest of a committed patch/config directory."""
    entries = []
    for item in sorted(Path(path).rglob('*')):
        if item.is_file():
            entries.append((str(item), digest(item)))
    if not entries:
        raise RuntimeError('Empty kernel input directory: ' + str(path))
    blob = json.dumps(entries, sort_keys=True).encode()
    return hashlib.sha256(blob).hexdigest()

def entries():
    rows = json.loads((ROOT / 'project/provenance/import.json').read_text())['sources']
    return [{**row, 'commit': git(ROOT / row['path'], 'rev-parse', 'HEAD')} for row in rows]

def verify_clean(path):
    status = git(path, 'status', '--porcelain=v1')
    if status:
        raise RuntimeError('Uncommitted source changes: ' + str(path) + '\n' + status)
    directory = Path(git(path, 'rev-parse', '--absolute-git-dir'))
    if (directory / 'objects/info/alternates').exists():
        raise RuntimeError('External object store forbidden: ' + str(path))

def version_file_facts():
    text = (ROOT / 'target/linux/generic/kernel-6.18').read_text()
    version = re.search(r'^LINUX_VERSION-6\.18 = (\S+)', text, re.M).group(1)
    digest_line = re.search(r'^LINUX_KERNEL_HASH-6\.18\.\d+ = ([0-9a-f]{64})', text, re.M)
    return version, digest_line.group(1)

def kernel_tarball_path():
    return ROOT / 'dl' / KERNEL_TARBALL

def require_tarball():
    path = kernel_tarball_path()
    if not path.is_file():
        raise RuntimeError('Missing locked kernel tarball ' + str(path) +
                           '; place the upstream ' + KERNEL_TARBALL +
                           ' there (digest must match target/linux/generic/kernel-6.18)')
    if digest(path) != version_file_facts()[1]:
        raise RuntimeError('Kernel tarball digest does not match target/linux/generic/kernel-6.18')
    return {'filename': KERNEL_TARBALL, 'url': KERNEL_URL,
            'sha256': digest(path), 'bytes': path.stat().st_size}

def lock():
    rows = entries()
    for row in rows:
        verify_clean(ROOT / row['path'])
    version, expected_hash = version_file_facts()
    if version != '.53':
        raise RuntimeError('Unexpected kernel version file: ' + version)
    archive = require_tarball()
    kernel = next(row for row in rows if row['name'] == 'airoha-kernel')
    kernel['role'] = 'reference-only'
    kernel['build_input'] = False
    kernel['note'] = ('Sirherobrine23 fork kept pinned for the future xPON port; '
                      'not used by firmware builds on this branch')
    patches = {name: manifest(name) for name in KERNEL_PATCH_SETS}
    configs = {name: digest(ROOT / name) for name in KERNEL_CONFIG_FILES}
    active = json.loads((ROOT / 'project/config/active-feeds.json').read_text())
    data = {'schema': 2, 'base_commit': '4e3279d2a252c4ce5bf3a5899b16d29e37fc053b',
            'kernel': {'version': KERNEL_VERSION, 'archive': archive,
                       'patches': patches, 'configs': configs,
                       'package_version': KERNEL_VERSION},
            'sources': rows, 'active_feeds': active, 'hardware_verified': False}
    LOCK.write_text(json.dumps(data, indent=2) + '\n')
    (ROOT / 'project/source-lock.mk').write_text(
        '# Generated by project/scripts/sources.py lock; commit with source-lock.json.\n'
        'XG2010G_KERNEL_VERSION:=' + KERNEL_VERSION + '\n'
        'XG2010G_KERNEL_TARBALL:=' + KERNEL_TARBALL + '\n'
        'XG2010G_KERNEL_HASH:=' + archive['sha256'] + '\n'
        'XG2010G_KERNEL_PATCHES_SHA256:=' + hashlib.sha256(
            json.dumps(patches, sort_keys=True).encode()).hexdigest() + '\n')
    print('Locked', len(rows), 'reference sources; kernel tarball',
          archive['sha256'][:16], '+ patch sets')

def check():
    data = json.loads(LOCK.read_text())
    if data.get('schema') != 2:
        raise RuntimeError('source-lock.json schema is not the tarball-kernel schema 2')
    version, expected_hash = version_file_facts()
    kernel = data['kernel']
    if kernel['version'] != KERNEL_VERSION or version != '.53':
        raise RuntimeError('Kernel version drifted from the lock')
    path = kernel_tarball_path()
    if not path.is_file() or digest(path) != kernel['archive']['sha256']:
        raise RuntimeError('Missing or modified locked kernel tarball')
    if kernel['archive']['sha256'] != expected_hash:
        raise RuntimeError('Lock disagrees with target/linux/generic/kernel-6.18 digest')
    for name, want in kernel['patches'].items():
        if manifest(name) != want:
            raise RuntimeError('Kernel patch set changed without lock update: ' + name)
    for name, want in kernel['configs'].items():
        if digest(ROOT / name) != want:
            raise RuntimeError('Kernel config input changed without lock update: ' + name)
    seed = (ROOT / 'project/config/xg2010g.config').read_text()
    if re.search(r'^CONFIG_KERNEL_GIT_', seed, re.M):
        raise RuntimeError('Config seed still pins an external git kernel')
    for row in data['sources']:
        path_ = ROOT / row['path']
        verify_clean(path_)
        if git(path_, 'rev-parse', 'HEAD') != row['commit']:
            raise RuntimeError('Source changed without lock update: ' + row['name'])
        indexed = git(ROOT, 'ls-files', '-s', '--', row['path']).split()
        if not indexed or indexed[0] != '160000' or indexed[1] != row['commit']:
            raise RuntimeError('Parent gitlink not synchronized: ' + row['path'])
    print('PASS: pinned kernel tarball + committed patch sets, clean pinned sources,',
          'independent object stores')

def restore():
    check()
    print('Kernel source restores from the committed upstream tarball plus the',
          'committed patch sets; nothing to regenerate from a git fork')

def configure():
    data = json.loads(LOCK.read_text())
    active = data['active_feeds']
    lines = ['src-link ' + row['name'].split('/')[-1] + ' ' + str(ROOT / row['path'])
             for row in data['sources']
             if row['name'].startswith('feeds/') and row['name'].split('/')[-1] in active]
    (ROOT / 'feeds.conf').write_text('\n'.join(lines) + '\n')
    config = (ROOT / 'project/config/xg2010g.config').read_text()
    config = re.sub(r'^(?:# )?CONFIG_KERNEL_GIT_[A-Z_]*(?:=.*| is not set)\n', '', config,
                    flags=re.M)
    (ROOT / '.config').write_text(config)
    # Existing checkouts may still link the old JS recipe. Remove only generated
    # feed symlinks for the two DockerMan recipes now owned by this tree.
    for name in ('luci-app-dockerman', 'luci-lib-docker'):
        for link in (ROOT / 'package/feeds').glob('*/' + name):
            if link.is_symlink():
                link.unlink()
    run('./scripts/feeds', 'update', '-a')
    wanted = json.loads((ROOT / 'project/config/feed-packages.json').read_text())
    run('./scripts/feeds', 'install', *wanted)
    run('make', '-j1', 'defconfig')
    effective = (ROOT / '.config').read_text()
    if re.search(r'^CONFIG_KERNEL_GIT_CLONE_URI=".+"$', effective, re.M):
        raise RuntimeError('Resolved .config still enables an external git kernel')
    print('Configured independent XG2010G inputs (upstream tarball kernel)')

def bundle():
    dest = ROOT / 'releases/source-bundles'
    dest.mkdir(parents=True, exist_ok=True)
    rows = [{'name': 'main', 'path': '.'}] + entries()
    for row in rows:
        path = ROOT / row['path']
        sha = git(path, 'rev-parse', 'HEAD')
        count = git(path, 'rev-list', '--count', 'HEAD')
        name = row['name'].replace('/', '-') + '-' + sha[:12] + '-n' + count + '.bundle'
        output = dest / name
        if not output.exists():
            run('git', '-C', str(path), 'bundle', 'create', str(output), '--all')
        run('git', '-C', str(path), 'bundle', 'verify', str(output))
    print('Local recovery bundles:', dest)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['lock', 'check', 'restore', 'configure', 'bundle'])
    args = parser.parse_args()
    try:
        globals()[args.action]()
    except (RuntimeError, subprocess.CalledProcessError) as exc:
        print('FAIL:', exc, file=sys.stderr)
        sys.exit(1)
