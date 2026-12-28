#!/usr/bin/env python3
"""Compile production UART instrumentation; emulated UART is not hardware acceptance."""
from pathlib import Path
import subprocess,tempfile,shutil,json
ROOT=Path(__file__).resolve().parents[1]
def main():
    with tempfile.TemporaryDirectory(prefix='adapter-uart-') as d:
        folder=Path(d)
        modbus=ROOT/'.pio/libdeps/ShineWifiX/ModbusMaster/src'
        if not (modbus/'ModbusMaster.cpp').is_file():
            raise SystemExit('Install ShineWifiX dependencies with PlatformIO first.')
        common=['g++','-std=c++17','-Wall','-Wextra','-I'+str(ROOT/'tests/support'),'-I'+str(ROOT/'SRC/ShineWiFi-ModBus')]
        for name,extra in [('test_adapter_uart.cpp',['-Werror']),('test_adapter_uart_modbus.cpp',['-I'+str(modbus),str(modbus/'ModbusMaster.cpp')])]:
            binary=folder/Path(name).stem
            result=subprocess.run(common+extra+[str(ROOT/'tests'/name),'-o',str(binary)])
            if result.returncode:return result.returncode
            result=subprocess.run([str(binary)])
            if result.returncode:return result.returncode
        src=folder/'src'
        shutil.copytree(ROOT/'SRC/ShineWiFi-ModBus',src,ignore=shutil.ignore_patterns('Config.h'))
        (src/'Config.h').write_text('#define UPDATE_USER "admin"\n#define UPDATE_PASSWORD "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"\n#define APPassword "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"\n#define HOSTNAME "growatt"\n')
        binary=folder/'uart-http'
        result=subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DESP8266','-DADAPTER_DIAGNOSTICS=1','-DADAPTER_BUILD_ID="secure-test-usb"','-include',str(ROOT/'tests/uart_adapter_support/ESP8266WiFi.h'),'-I'+str(ROOT/'tests/uart_adapter_support'),'-I'+str(ROOT/'tests/admin_adapter_support'),'-I'+str(ROOT/'tests/support'),'-I'+str(src),str(src/'AdapterDiagnostics.cpp'),str(src/'AdminAccess.cpp'),str(ROOT/'tests/test_adapter_uart_http.cpp'),'-o',str(binary)])
        if result.returncode:return result.returncode
        result=subprocess.run([str(binary)],capture_output=True,text=True)
        if result.returncode:
            print(result.stdout+result.stderr);return result.returncode
        lines=result.stdout.splitlines();data=json.loads(lines[0])
        assert data['schema']==1 and data['capacity']==dict(tx=16,rx=256,drained=32)
        assert data['failed_read']['rx']['hex']=='01030200'
        assert data['last_read']['first_rx_ms'] is None
        assert data['failed_read']['rx']['total']==4
        large=json.loads(lines[1])['failed_read']['rx']
        assert large['total']==500 and large['used']==256 and large['truncated']
        assert large['hex']==bytes(range(256)).hex()
        print(lines[-1])
        return 0
if __name__=='__main__':raise SystemExit(main())
