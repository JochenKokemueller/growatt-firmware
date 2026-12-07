"""Exercise the probe CLI against real HTTP responses, including hostile schemas."""
import copy
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import threading
import unittest
ROOT = Path(__file__).resolve().parents[1]
VALID = dict(schema=1, build_id='diag-test', mac='02:00:00:00:00:02', reset_reason=0,
             uptime_ms=1234, wifi_status=3, rssi=-70, free_heap=18000, max_block=16000,
             max_loop_gap_ms=2001, capacity=64, dropped=0,
             events=[[1,1200,12,3,4,3171,1,226,2001,115200]])
class ProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                if cls.raw_reply is not None:
                    self.wfile.write(cls.raw_reply);return
                body=json.dumps(cls.payload).encode()
                self.send_response(200);self.send_header('Content-Type','application/json');self.end_headers();self.wfile.write(body)
            def log_message(self,*args): pass
        cls.server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
        cls.thread=threading.Thread(target=cls.server.serve_forever,daemon=True);cls.thread.start()
    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown();cls.server.server_close();cls.thread.join()
    def run_probe(self,payload,raw_reply=None):
        type(self).payload=payload
        type(self).raw_reply=raw_reply
        return subprocess.run([sys.executable,str(ROOT/'diagnostics/check_adapter_probe.py'),'--url',f'http://127.0.0.1:{self.server.server_port}','--mac','02:00:00:00:00:02','--build-id','diag-test'],capture_output=True,text=True)
    def test_valid_real_http_snapshot(self):
        r=self.run_probe(VALID);self.assertEqual(r.returncode,0,r.stderr+r.stdout);self.assertIn('PASS:',r.stdout)
    def test_wrong_device_or_build_is_rejected(self):
        for key,value in [('mac','02:00:00:00:00:01'),('build_id','wrong')]:
            with self.subTest(key=key):
                data=copy.deepcopy(VALID);data[key]=value;self.assertNotEqual(self.run_probe(data).returncode,0)
    def test_extra_secrets_never_reach_output(self):
        for payload in [dict(VALID, password='SECRET_SENTINEL'),dict(VALID,events=[['SECRET_SENTINEL']]),['SECRET_SENTINEL']]:
            r=self.run_probe(payload);self.assertNotEqual(r.returncode,0);self.assertNotIn('SECRET_SENTINEL',r.stdout+r.stderr)
    def test_invalid_integer_shapes_are_rejected(self):
        values=[('uptime_ms',True),('max_block',19000),('free_heap',0),('rssi',5),('dropped',-1),('capacity',65),('events',[[1]*9]),('events',[VALID['events'][0]]*65)]
        for key,value in values:
            with self.subTest(key=key):
                data=copy.deepcopy(VALID);data[key]=value;self.assertNotEqual(self.run_probe(data).returncode,0)
    def test_malformed_http_cannot_expose_remote_text(self):
        r=self.run_probe(VALID,b'SECRET_HTTP_SENTINEL\r\n\r\n')
        self.assertNotEqual(r.returncode,0)
        self.assertNotIn('SECRET_HTTP_SENTINEL',r.stdout+r.stderr)
        self.assertNotIn('Traceback',r.stderr)
    def test_duplicate_identity_keys_are_rejected(self):
        body=json.dumps(VALID).replace('"mac":', '"mac":"02:00:00:00:00:01","mac":').encode()
        raw=b'HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: '+str(len(body)).encode()+b'\r\n\r\n'+body
        r=self.run_probe(VALID,raw)
        self.assertNotEqual(r.returncode,0)
        self.assertNotIn('PASS:',r.stdout)
    def test_event_ranges_are_checked(self):
        for index,value in [(0,True),(1,-1),(2,255),(3,255),(4,256),(5,65536),(6,-1),(7,256),(8,4294967296),(9,-2147483649)]:
            with self.subTest(index=index):
                data=copy.deepcopy(VALID);data['events'][0][index]=value;self.assertNotEqual(self.run_probe(data).returncode,0)
if __name__=='__main__': unittest.main()
