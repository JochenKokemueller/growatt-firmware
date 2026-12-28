#!/usr/bin/env python3
"""Read-only security acceptance by default; optional UART test only for USB spare."""
import argparse
import json
from pathlib import Path
import socket
import sys
if __package__ in (None,''):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from diagnostics.admin_client import AdminClient,AdminClientError,load_credentials,PROFILES
from diagnostics.check_adapter_probe import unique_object
from diagnostics.device_targets import load_targets
PAIR=b'operation=W&registerType=H&type=16b&function=16&reg=3038&val=40960&val2=5947'

def direct_writes(before,after):
    if after['uptime_ms']<before['uptime_ms']:raise AdminClientError('Device restarted during observation')
    seq=before['events'][-1][0] if before['events'] else 0
    end=after['events'][-1][0] if after['events'] else 0
    n=(end-seq)&0xffffffff
    if n>len(after['events']):raise AdminClientError('Trace coverage incomplete')
    events=after['events'][-n:] if n else []
    if any(e[0]!=((seq+i+1)&0xffffffff) for i,e in enumerate(events)):raise AdminClientError('Trace coverage incomplete')
    return [e for e in events if e[2] in (11,12) and e[3]==4]

def main():
    p=argparse.ArgumentParser();p.add_argument('--config',type=Path,required=True);p.add_argument('--profile',required=True,choices=PROFILES);p.add_argument('--uart-test',action='store_true');a=p.parse_args()
    if a.uart_test and a.profile!='UsbTestboard':p.error('UART acceptance is restricted to the disconnected USB spare')
    rows=[]
    try:
        inventory=load_targets(a.config);device=inventory['devices'][a.profile]
        a.url=device['url'];a.mac=device['mac'];a.build_id=device['build_id'];a.credentials_file=inventory['credentials_file']
        with AdminClient(a.url,load_credentials(a.credentials_file,a.profile)) as c:
            first=c.verify_identity(a.mac,a.build_id)
            cases=[('GET','/firmware',False,401),('GET','/__adapter_diag',False,401),('GET','/firmware',True,200),('GET','/admin',True,200),('GET','/StartAp',True,405),('GET','/postCommunicationModbus',True,404)]
            for method,path,auth,expected in cases:
                status,_=c._request(method,path,authenticated=auth);ok=status==expected;rows.append({'test':method+' '+path+(' authenticated' if auth else ' anonymous'),'http_status':status,'ok':ok})
                if not ok:raise AdminClientError('Unexpected access policy result')
            status,raw=c._request('GET','/status');data=json.loads(raw,object_pairs_hook=unique_object)
            if status!=200 or data.get('Mac','').lower()!=a.mac.lower() or type(data.get('Cnt')) is not int:raise AdminClientError('Invalid normal status identity')
            if c.url.port in (None,80):
                try:
                    with socket.create_connection((c.url.hostname,8080),timeout=1):raise AdminClientError('Unexpected debug listener')
                except ConnectionRefusedError:rows.append({'test':'debug TCP 8080 closed','ok':True})
            if a.uart_test:
                for name,path,body,content_type,authenticated,extra,expected in [
                    ('unauthorized pair','/postQueryModbus',PAIR,'text/plain',False,None,401),
                    ('missing token','/postQueryModbus',PAIR,'text/plain',True,None,403),
                    ('removed form has no dispatch','/postCommunicationModbus_p',b'operation=W&registerType=H&type=16b&reg=3048&val=100','application/x-www-form-urlencoded',False,None,404)]:
                    before=c.get_diagnostic();status,_=c._request('POST',path,body,content_type,extra,authenticated);after=c.get_diagnostic();ok=status==expected and not direct_writes(before,after);rows.append({'test':name,'http_status':status,'ok':ok})
                    if not ok:raise AdminClientError('Rejected request reached UART or wrong response')
                c.verify_identity(a.mac,a.build_id)
                status,raw=c._request('POST','/postQueryModbus',b'operation=R&registerType=I&type=16b&reg=3171&val=','application/x-www-form-urlencoded')
                if status!=200 or raw!=b'Read 16b Input register 3171 impossible - not connected?':raise AdminClientError('Unexpected spare read result')
                rows.append({'test':'NAS read path: expected E2 without inverter','ok':True})
                token=c.get_token();before=c.get_diagnostic();status,raw=c._request('POST','/postQueryModbus',PAIR,'text/plain',{'X-Growatt-CSRF':token});after=c.get_diagnostic();events=direct_writes(before,after)
                ok=status==200 and raw==b'Write Holding register pair 3038/3039 failed (Modbus error 0xE2)' and len(events)==2 and all(e[3:7]==[4,16,3038,2] for e in events) and events[-1][7]==226
                rows.append({'test':'one authorized pair: real UART E2 without inverter','ok':ok})
                if not ok:raise AdminClientError('Unexpected authorized spare UART result')
                before=after;status,_=c._request('POST','/postQueryModbus',PAIR,'text/plain',{'X-Growatt-CSRF':token});after=c.get_diagnostic();ok=status==403 and not direct_writes(before,after);rows.append({'test':'replayed token rejected without UART','ok':ok})
                if not ok:raise AdminClientError('Replay policy failure')
                for value in (9,11,10):
                    body=f'operation=W&registerType=H&type=16b&function=6&reg=3067&val={value}'.encode()
                    token=c.get_token();before=c.get_diagnostic()
                    status,raw=c._request('POST','/postQueryModbus',body,'text/plain',{'X-Growatt-CSRF':token})
                    reply_type=c.content_type
                    after=c.get_diagnostic();events=direct_writes(before,after)
                    if value!=10:
                        ok=status==403 and not events
                        name=f'minimum SOC {value} rejected without UART'
                    else:
                        ok=status==200 and reply_type=='text/plain' and raw==b'Write 16b Holding register 3067 failed (Modbus error 0xE2)' and len(events)==2 and all(e[3:7]==[4,6,3067,1] for e in events) and [e[2] for e in events]==[11,12] and [e[7] for e in events]==[0,226]
                        name='minimum SOC 10: real UART E2 without inverter'
                    rows.append({'test':name,'http_status':status,'ok':ok})
                    if not ok:raise AdminClientError('Unexpected minimum SOC spare policy result')
            last=c.get_diagnostic()
            if last['uptime_ms']<first['uptime_ms']:raise AdminClientError('Unexpected reset during acceptance')
        print(json.dumps({'exit_code':0,'identity_verified':True,'uart_test':a.uart_test,'cases':rows}));print('PASS: expected authenticated adapter access policy received');return 0
    except (AdminClientError,OSError,ValueError,TypeError,KeyError):
        print(json.dumps({'exit_code':1,'completed_cases':rows}));print('FAIL: device security acceptance unavailable or invalid; no automatic retry');return 1
if __name__=='__main__':raise SystemExit(main())
