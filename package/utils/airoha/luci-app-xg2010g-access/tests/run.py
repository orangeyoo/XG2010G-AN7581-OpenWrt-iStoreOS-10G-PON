#!/usr/bin/env python3
"""Run actual ucode planner/controller with offline I/O failure fixtures."""
import argparse
from pathlib import Path
import subprocess
import tempfile
p=argparse.ArgumentParser()
p.add_argument('--ucode',required=True)
a=p.parse_args()
r=Path(__file__).resolve().parents[1]
libs=r/'root/usr/share/ucode'
subprocess.run([a.ucode,'-L',str(libs),str(r/'tests/plan.uc')],check=True)
with tempfile.TemporaryDirectory(prefix='xr-access-controller-') as tmp:
    source=(r/'root/usr/share/rpcd/ucode/xg2010g.access').read_text()
    source=source.replace("return { 'xg2010g.access': {","let controller = { 'xg2010g.access': {")
    source+='\n'+(r/'tests/backend.uc').read_text()
    target=Path(tmp)/'backend.uc'
    target.write_text(source)
    subprocess.run([a.ucode,'-L',str(r/'tests/mocks'),'-L',str(libs),str(target)],check=True)
print('Access offline tests passed (planner and mocked I/O; no hardware/network validation)')
