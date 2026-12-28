#!/usr/bin/env python3
"""Derive a private per-device secure build without changing original settings."""
import argparse
import re
import sys
from pathlib import Path
if __package__ in (None,''):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from diagnostics.admin_client import PROFILES,load_credentials

def derive_configuration(source,credentials):
    if set(credentials)!={'username','password','ap_password'} or not re.fullmatch(r'[A-Za-z0-9._-]{1,32}',credentials['username']) or any(not re.fullmatch(r'[A-Za-z0-9_-]{32,63}',credentials[k]) for k in ['password','ap_password']):
        raise ValueError('Invalid secure configuration')
    text=source.decode('utf-8')
    for key,value in [('UPDATE_USER',credentials['username']),('UPDATE_PASSWORD',credentials['password']),('APPassword',credentials['ap_password'])]:
        text,count=re.subn(r'(?m)^[ \t]*#define[ \t]+'+key+r'[ \t]+[^\r\n]*',lambda m:'#define '+key+' "'+value+'"',text)
        if count!=1:raise ValueError('Invalid private configuration layout')
    text=re.sub(r'(?m)^[ \t]*#define[ \t]+ENABLE_(?:SERIAL|WEB|TELNET)_DEBUG\b[^\r\n]*','',text)
    return text.encode('utf-8')

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--profile',required=True,choices=PROFILES);parser.add_argument('--build-id',required=True);parser.add_argument('--credentials-file',type=Path,required=True);args=parser.parse_args()
    try:
        load_credentials(args.credentials_file,args.profile)
        if not re.fullmatch(r'secure-[A-Za-z0-9._-]{1,56}',args.build_id):raise ValueError()
        from diagnostics import build_adapter_probe
        return build_adapter_probe.main(['--profile',args.profile,'--build-id',args.build_id,'--credentials-file',str(args.credentials_file)])
    except (OSError,ValueError,TypeError):
        print('FAIL: secure build preparation failed');return 1
if __name__=='__main__':raise SystemExit(main())
