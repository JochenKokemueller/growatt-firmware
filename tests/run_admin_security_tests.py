#!/usr/bin/env python3
"""Compile shared production security policy and state machines on the host."""
import argparse
from pathlib import Path
import subprocess
import tempfile
ROOT=Path(__file__).resolve().parents[1]
def main():
 p=argparse.ArgumentParser();p.add_argument('--suite',choices=['policy','dispatch','upload','portal']);a=p.parse_args()
 suites=[a.suite] if a.suite else ['policy','dispatch','upload','portal']
 for suite in suites:
  if suite=='dispatch':
   from run_modbus_write_tests import run
   for enabled in (0,1):
    rc=run(enabled,'test_admin_dispatch.cpp')
    if rc:return rc
   continue
  with tempfile.TemporaryDirectory(prefix='growatt-admin-') as folder:
   binary=Path(folder)/suite
   r=subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-include','initializer_list','-I'+str(ROOT/'SRC/ShineWiFi-ModBus'),str(ROOT/'tests'/('test_admin_'+suite+'.cpp' if suite!='portal' else 'test_secure_portal.cpp')),'-o',str(binary)])
   if r.returncode:return r.returncode
   r=subprocess.run([str(binary)])
   if r.returncode:return r.returncode
 return 0
if __name__=='__main__':raise SystemExit(main())
