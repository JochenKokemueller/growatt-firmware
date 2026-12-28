#!/usr/bin/env python3
"""Validate an adapter diagnostic response before printing its safe fields."""
import argparse
import http.client
import json
import re
import urllib.request
import sys
from pathlib import Path

ID = re.compile(r'[A-Za-z0-9._-]{1,64}\Z')
MAC = re.compile(r'(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\Z')
NUMBERS = {'schema','reset_reason','uptime_ms','wifi_status','rssi','free_heap',
           'max_block','max_loop_gap_ms','capacity','dropped'}
def integer(value, low=0, high=0xffffffff):
    return type(value) is int and low <= value <= high

def validate(data, mac, build_id):
    if type(data) is not dict or set(data) != NUMBERS | {'mac','build_id','events'}:
        return False
    if not all(integer(data[k], -127 if k=='rssi' else 0, 0 if k=='rssi' else 0xffffffff) for k in NUMBERS):
        return False
    if data['schema']!=1 or data['capacity']!=64 or not 0<data['max_block']<=data['free_heap'] or data['wifi_status']>255:
        return False
    if type(data['mac']) is not str or not MAC.fullmatch(data['mac']) or data['mac'].lower()!=mac.lower():
        return False
    if type(data['build_id']) is not str or not ID.fullmatch(data['build_id']) or data['build_id']!=build_id:
        return False
    events=data['events']
    if type(events) is not list or len(events)>64:
        return False
    bounds=[(0,0xffffffff),(0,0xffffffff),(1,12),(0,5),(0,255),(0,65535),(0,65535),(0,255),(0,0xffffffff),(-0x80000000,0x7fffffff)]
    return all(type(row) is list and len(row)==10 and all(integer(v,*bound) for v,bound in zip(row,bounds)) for row in events)

def unique_object(pairs):
    result={}
    for key,value in pairs:
        if key in result:
            raise ValueError('Duplicate diagnostic key')
        result[key]=value
    return result

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--url',required=True);parser.add_argument('--mac',required=True);parser.add_argument('--build-id',required=True)
    parser.add_argument('--credentials-file',type=Path);parser.add_argument('--profile',choices=['UsbTestboard','Esp12FAdapter'])
    args=parser.parse_args()
    if bool(args.credentials_file)!=bool(args.profile):parser.error('credentials-file and profile are required together')
    if not MAC.fullmatch(args.mac) or not ID.fullmatch(args.build_id):
        print('FAIL: invalid expected identity');return 1
    try:
        if args.credentials_file:
            sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
            from diagnostics.admin_client import AdminClient,AdminClientError,load_credentials
            try:
                with AdminClient(args.url,load_credentials(args.credentials_file,args.profile)) as client:
                    data=client.verify_identity(args.mac,args.build_id)
            except AdminClientError:raise ValueError('Authenticated probe failed') from None
        else:
            opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))
            with opener.open(args.url.rstrip('/')+'/__adapter_diag',timeout=8) as response:
                if response.status!=200 or response.headers.get_content_type()!='application/json':
                    print('FAIL: unexpected diagnostic HTTP response');return 1
                raw=response.read(16385)
            if len(raw)>16384:
                print('FAIL: diagnostic response exceeds size limit');return 1
            data=json.loads(raw,object_pairs_hook=unique_object)
    except (OSError,ValueError,http.client.HTTPException):
        print('FAIL: diagnostic endpoint unavailable or invalid JSON');return 1
    if not validate(data,args.mac,args.build_id):
        print('FAIL: diagnostic identity or schema mismatch');return 1
    print(json.dumps(data,sort_keys=True));print('PASS: expected adapter diagnostic snapshot received');return 0
if __name__=='__main__':raise SystemExit(main())
