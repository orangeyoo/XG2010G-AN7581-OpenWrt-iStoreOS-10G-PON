#!/usr/bin/env python3
"""Offline recovery source import/build. Reference input is read-only.
Import records HEAD plus tracked worktree patch and excludes untracked outputs.
Build requires committed inputs and verifies every recorded file hash.
Recovery builds additionally apply the locked recovery-only source patch and
config fragment, then fail closed unless the resolved .config proves the
recovery policy: ENV_IS_NOWHERE, no AIROHA_UBI_ENV/UBI attach or volume
write path, no boot menu, direct HTTP recovery boot, read-only MTD backup."""
import argparse
import copy
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[2]
OWN = ROOT / 'project/recovery'
def git(p, *args):
    return subprocess.check_output(['git', '-C', str(p), *args])
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def source_filter(member, destination):
    # Python 3.10 distro data_filter resolves symlinks from the archive root.
    # Validate their actual parent-relative target, retaining all data checks.
    checked = copy.copy(member)
    if member.issym():
        if os.path.isabs(member.linkname):
            raise tarfile.AbsoluteLinkError(member)
        checked.linkname = os.path.join(os.path.dirname(member.name), member.linkname)
    filtered = tarfile.data_filter(checked, destination)
    if member.issym():
        filtered.linkname = member.linkname
    return filtered
def fragment_operations(text):
    """Turn a defconfig-style fragment into scripts/config operations."""
    ops = []
    for raw in text.splitlines():
        line = raw.strip()
        off = re.fullmatch(r'#\s*(CONFIG_[A-Za-z0-9_]+) is not set', line)
        if off:
            ops += ['--disable', off.group(1)]
            continue
        if not line or line.startswith('#'):
            continue
        on = re.fullmatch(r'(CONFIG_[A-Za-z0-9_]+)=(.*)', line)
        if not on:
            raise RuntimeError('Unparsable recovery fragment line: ' + raw)
        name, value = on.groups()
        if value == 'y':
            ops += ['--enable', name]
        elif value == 'n':
            ops += ['--disable', name]
        else:
            ops += ['--set-val', name, value]
    if not ops:
        raise RuntimeError('Empty recovery fragment')
    return ops
def config_state(path):
    state = {}
    for line in path.read_text().splitlines():
        if line.startswith('CONFIG_') and '=' in line:
            key, _, value = line.partition('=')
            state[key] = value
        else:
            off = re.fullmatch(r'# (CONFIG_\w+) is not set', line)
            if off:
                state[off.group(1)] = 'n'
    return state

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('action', choices=['import', 'check', 'build'])
    ap.add_argument('--reference', type=Path)
    ap.add_argument('--integration', type=Path)
    ap.add_argument('--fragment', type=Path,
                    help='recovery config fragment input (recovery-config-fragment)')
    ap.add_argument('--patch', type=Path,
                    help='recovery source patch input (recovery-source.patch)')
    a = ap.parse_args()
    if a.action == 'import':
        if OWN.exists(): raise RuntimeError('Refusing to overwrite recovery input')
        ref, integration = a.reference, a.integration
        if not ref or not integration: ap.error('import needs reference and integration')
        if not a.fragment or not a.patch: ap.error('recovery import needs fragment and patch')
        OWN.mkdir(parents=True)
        head = git(ref, 'rev-parse', 'HEAD').decode().strip()
        archive = OWN / 'upstream.tar.gz'
        with archive.open('wb') as f:
            subprocess.run(['git','-C',str(ref),'archive','--format=tar.gz',head],stdout=f,check=True)
        patch = OWN / 'reference-worktree.patch'
        patch.write_bytes(git(ref,'diff','--binary','HEAD','--'))
        dest = OWN / 'integration'; dest.mkdir()
        for p in integration.iterdir():
            if p.is_file(): (dest/p.name).write_bytes(p.read_bytes())
        (OWN/'recovery-config-fragment').write_bytes(a.fragment.read_bytes())
        (OWN/'recovery-source.patch').write_bytes(a.patch.read_bytes())
        status = git(ref,'status','--porcelain=v1').decode()
        lock = {'schema':1,'reference_head':head,'reference_status':status,
            'untracked_policy':'Excluded generated tf-a fiptool and dependency outputs; never implicit build inputs',
            'dependencies':'tf-a, lib/lwip/lwip, dts/upstream are tracked in the same Git archive; no gitlinks',
            'target':'an7581_gemtek_xg2010g_defconfig',
            'artifact':'u-boot.bin (not BL2/FIP package)',
            'experimental_execution':False,'deployable':False,'bootloader_supported':False,
            'recovery_fragment':'recovery-config-fragment',
            'recovery_patch':'recovery-source.patch',
            'recovery_policy':'XG2010G recovery-only overlay: ENV_IS_NOWHERE, no AIROHA_UBI_ENV, no UBI attach or volume write/rebuild from any boot or HTTP path, no flash-all or generic write, no boot menu; default boot is the HTTP recovery service; read-only MTD backup retained; dedicated physical interface compiled in but disabled',
            'recovery_required_config':{
                'CONFIG_TARGET_AN7581':'y','CONFIG_AIROHA_HTTP_RECOVERY':'y','CONFIG_CMD_HTTPD':'y',
                'CONFIG_NET_LWIP':'y','CONFIG_XG2010G_RECOVERY':'y','CONFIG_ENV_IS_NOWHERE':'y',
                'CONFIG_MTD':'y','CONFIG_DM_MTD':'y','CONFIG_MTD_SPI_NAND':'y','CONFIG_ENV_OVERWRITE':'y',
                'CONFIG_AUTOBOOT':'y','CONFIG_BOOTDELAY':'-2'},
            'recovery_forbidden_config':[
                'CONFIG_AIROHA_UBI_ENV','CONFIG_ENV_IS_IN_UBI','CONFIG_ENV_IS_IN_MTD','CONFIG_MTD_UBI',
                'CONFIG_UBI_BLOCK','CONFIG_CMD_UBI','CONFIG_CMD_UBI_RENAME','CONFIG_MTD_UBI_FASTMAP',
                'CONFIG_CMD_BOOTMENU','CONFIG_AUTOBOOT_MENU_SHOW','CONFIG_AUTOBOOT_KEYED',
                'CONFIG_CMD_MTD','CONFIG_XR_RESTORE_OFFLINE_EXPERIMENT'],
            'files':{str(p.relative_to(OWN)):sha(p) for p in OWN.rglob('*') if p.is_file()}}
        (OWN/'source-lock.json').write_text(json.dumps(lock,indent=2)+'\n')
        print('Imported pinned source plus explicit worktree patch:',OWN)
        return
    lock=json.loads((OWN/'source-lock.json').read_text())
    for name,digest in lock['files'].items():
        if sha(OWN/name)!=digest: raise RuntimeError('Source digest mismatch: '+name)
    print('PASS source archive, local reference patch and integration digests',flush=True)
    if a.action=='check': return
    for key in ('recovery_fragment','recovery_patch','recovery_required_config',
                'recovery_forbidden_config'):
        if key not in lock: raise RuntimeError('Recovery lock missing '+key)
    out=ROOT/'releases'/('recovery-'+datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ'))
    out.mkdir(parents=True)
    facts={'status':'blocked','source_lock_sha256':sha(OWN/'source-lock.json'),'stages':[], 'hardware_verified':False}
    try:
        if git(ROOT,'status','--porcelain=v1').strip():
            raise RuntimeError('Commit all canonical build inputs before firmware build (source-lock policy)')
        src=out/'source'; src.mkdir()
        with tarfile.open(OWN/'upstream.tar.gz') as t: t.extractall(src,filter=source_filter)
        def run(name,cmd):
            with (out/(name+'.log')).open('w') as f:
                r=subprocess.run(cmd,cwd=ROOT,stdout=f,stderr=subprocess.STDOUT)
            facts['stages'].append({'name':name,'command':cmd,'exit_code':r.returncode})
            if r.returncode: raise RuntimeError(name+' failed: '+str(out/(name+'.log')))
        run('reference-patch',['git','-C',str(src),'apply',str(OWN/'reference-worktree.patch')])
        run('recovery-patch',['git','-C',str(src),'apply',str(OWN/lock['recovery_patch'])])
        dst=src/'net/lwip/xr_restore'; dst.mkdir()
        for p in (OWN/'integration').iterdir():
            target=src/'net/lwip/httpd.c' if p.name=='httpd.c' else src/'net/lwip/Makefile' if p.name=='parent.Makefile' else dst/p.name
            target.write_bytes(p.read_bytes())
        bins=list((ROOT/'staging_dir').glob('toolchain-*/bin/aarch64-openwrt-linux-musl-gcc'))
        if len(bins)!=1: raise RuntimeError('Expected one project-owned AArch64 compiler')
        prefix=str(bins[0])[:-3]
        cmd=['make','-C',str(src),'O='+str(out/'objects'),'CROSS_COMPILE='+prefix]
        run('defconfig',cmd+[lock['target']])
        run('recovery-config',['bash',str(src/'scripts/config'),'--file',str(out/'objects/.config')]
            +fragment_operations((OWN/lock['recovery_fragment']).read_text()))
        run('recovery-olddefconfig',cmd+['olddefconfig'])
        state=config_state(out/'objects/.config')
        errors=['required '+k+'='+v+' but resolved '+str(state.get(k))
                for k,v in lock['recovery_required_config'].items() if state.get(k)!=v]
        errors+=['forbidden '+k+' resolved '+str(state.get(k))
                 for k in lock['recovery_forbidden_config'] if state.get(k) not in (None,'n')]
        facts['stages'].append({'name':'recovery-verify-config','exit_code':1 if errors else 0,'errors':errors})
        if errors: raise RuntimeError('Recovery config verification failed: '+'; '.join(errors))
        (out/'recovery.config').write_bytes((out/'objects/.config').read_bytes())
        facts['recovery-resolved-config.sha256']=sha(out/'recovery.config')
        run('board-build',cmd+['-j4','u-boot.bin'])
        facts['status']='linked-recovery-board-build-only'
        facts['u-boot.bin.sha256']=sha(out/'objects/u-boot.bin')
    except Exception as e:
        facts['error']=str(e)
        raise
    finally:
        (out/'evidence.json').write_text(json.dumps(facts,indent=2)+'\n')
        print('Evidence:',out,flush=True)
if __name__=='__main__': main()
