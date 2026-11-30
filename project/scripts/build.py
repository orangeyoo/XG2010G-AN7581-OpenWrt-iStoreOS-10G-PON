#!/usr/bin/env python3
"""Run a serialized XG2010G lab build and retain all evidence."""
import argparse
import datetime
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]

def git(*args):
    return subprocess.check_output(['git', '-C', str(ROOT), *args], text=True).strip()

def sha256(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jobs', type=int, default=min(16, os.cpu_count() or 1))
    args = parser.parse_args()
    if args.jobs < 1 or args.jobs > 64:
        parser.error('jobs must be 1..64')
    os.chdir(ROOT)
    os.environ['LC_ALL'] = 'C'
    if os.geteuid() == 0:
        os.environ['FORCE_UNSAFE_CONFIGURE'] = '1'
    releases = ROOT / 'releases'
    releases.mkdir(exist_ok=True)
    mutex = (releases / '.build.lock').open('w')
    fcntl.flock(mutex, fcntl.LOCK_EX | fcntl.LOCK_NB)
    if git('status', '--porcelain=v1'):
        raise RuntimeError('Commit all source inputs before building')
    subprocess.run([sys.executable, '-I', 'project/scripts/sources.py', 'check'], check=True)
    expected = (ROOT / 'project/config/resolved.sha256').read_text().strip()
    if sha256(ROOT / '.config') != expected:
        raise RuntimeError('Effective .config differs from committed resolved digest')
    commit = git('rev-parse', 'HEAD')
    build_id = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ') + '-' + commit[:12]
    output = releases / build_id
    output.mkdir()
    facts = {'schema': 1, 'build_id': build_id, 'main_commit': commit,
             'config_sha256': expected, 'source_lock_sha256': sha256(ROOT / 'project/source-lock.json'),
             'hardware_verified': False, 'flash_authorized': False,
             'status': 'running', 'stages': [], 'artifacts': []}
    evidence = output / 'evidence.json'
    def record():
        evidence.write_text(json.dumps(facts, indent=2) + '\n')
    def stage(name, command):
        record()
        with (output / (name + '.log')).open('w') as log:
            print(name + ': ' + ' '.join(command), flush=True)
            result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT)
        facts['stages'].append({'stage': name, 'command': command, 'exit_code': result.returncode})
        record()
        if result.returncode:
            raise RuntimeError(name + ' failed; inspect ' + str(output / (name + '.log')))
    try:
        record()
        for source in ['project/source-lock.json', 'project/source-lock.mk', '.config', '.gitmodules']:
            shutil.copyfile(ROOT / source, output / Path(source).name)
        if (ROOT / 'bin/targets/airoha/an7581').exists():
            shutil.move(str(ROOT / 'bin/targets/airoha/an7581'), str(output / 'preexisting-output'))
        stage('host-uci', [sys.executable, '-I', 'project/scripts/host_uci.py'])
        stage('source-tests', [sys.executable, '-I', '-m', 'unittest', 'discover', '-s', 'project/tests', '-v'])
        stage('prepare', ['make', '-j1', 'target/linux/prepare', 'V=s'])
        rejected = list((ROOT / 'build_dir').rglob('*.rej'))
        if rejected:
            raise RuntimeError('Rejected patches found: ' + str(rejected[:10]))
        stage('dts-driver-report', [sys.executable, '-I',
              'project/scripts/dts_driver_check.py', '--output', str(output)])
        stage('world', ['make', '-j' + str(args.jobs), 'V=s'])
        stage('image-check', [sys.executable, '-I', 'project/scripts/verify_images.py', '--output', str(output)])
        facts['status'] = 'build-and-image-verified-lab-only'
        for item in sorted((ROOT / 'bin/targets/airoha/an7581').iterdir()):
            if item.is_file():
                destination = output / item.name
                shutil.copy2(item, destination)
                facts['artifacts'].append({'name': item.name, 'bytes': item.stat().st_size, 'sha256': sha256(item)})
        if git('status', '--porcelain=v1'):
            raise RuntimeError('Build mutated tracked inputs; candidate not releasable')
    except Exception as exc:
        facts['status'] = 'failed'
        facts['failure'] = str(exc)
        record()
        raise
    record()
    print('LAB CANDIDATE:', output, flush=True)
    print('Not hardware verified; do not flash or connect a production PON', flush=True)

if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        print('FAIL:', error, file=sys.stderr)
        sys.exit(1)
