import base64,json,tempfile,threading,unittest,socket,subprocess,sys,urllib.parse
from pathlib import Path
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from diagnostics.admin_client import AdminClient,AdminClientError,load_credentials
from test_adapter_probe_checker import VALID
CREDS={'username':'admin','password':'A'*32,'ap_password':'B'*32}
class CredentialTests(unittest.TestCase):
 def test_private_distinct_schema_and_permissions(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'devices.json';data={'schema':1,'devices':{'UsbTestboard':dict(CREDS),'Esp12FAdapter':{'username':'admin','password':'C'*32,'ap_password':'D'*32}}};p.write_text(json.dumps(data));p.chmod(0o600)
   self.assertEqual(load_credentials(p,'UsbTestboard'),CREDS)
   data['schema']=True;p.write_text(json.dumps(data))
   with self.assertRaises(ValueError):load_credentials(p,'UsbTestboard')
   data['schema']=1;p.write_text(json.dumps(data))
   p.chmod(0o644)
   with self.assertRaises(ValueError):load_credentials(p,'UsbTestboard')
   p.chmod(0o600);data['devices']['Esp12FAdapter']['password']=CREDS['password'];p.write_text(json.dumps(data))
   with self.assertRaises(ValueError):load_credentials(p,'UsbTestboard')
class ClientTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  class Handler(BaseHTTPRequestHandler):
   protocol_version='HTTP/1.1'
   def reply(self,status,body,mime=None):
    body=body.encode();self.send_response(status);self.send_header('Content-Type',mime or cls.content_type);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
   def do_GET(self):
    cls.paths.append(self.path)
    cls.requests.append((self.path,self.headers.get('Authorization'),self.client_address))
    if cls.mode=='redirect':self.send_response(302);self.send_header('Location','http://127.0.0.1:'+str(cls.trap.server_port)+'/leak');self.send_header('Content-Length','0');self.end_headers();return
    if cls.mode=='bad-chunk':
     self.send_response(200);self.send_header('Content-Type','application/json');self.send_header('Transfer-Encoding','chunked');self.end_headers()
     self.wfile.write(b'invalid-size\r\n');self.close_connection=True;return
    if cls.mode=='chunk-eof':
     self.send_response(200);self.send_header('Content-Type','application/json');self.send_header('Transfer-Encoding','chunked');self.end_headers()
     self.wfile.write(b'1\r\n{\r\n');self.close_connection=True;return
    if cls.mode=='truncated':
     self.send_response(200);self.send_header('Content-Type','application/json');self.send_header('Content-Length','10');self.end_headers()
     self.wfile.write(b'{}');self.close_connection=True;return
    if cls.mode=='bad-status':
     self.wfile.write(b'Invalid HTTP response\r\n');self.close_connection=True;return
    if cls.mode=='portal':self.reply(404,'Not found');return
    if self.path=='/status':self.reply(200,json.dumps(cls.status_payload));return
    expected='Basic '+base64.b64encode(b'admin:'+b'A'*32).decode()
    if self.headers.get('Authorization')!=expected:self.reply(401,'{}');return
    if self.path=='/__adapter_diag':self.reply(200,json.dumps(cls.payload));return
    if self.path=='/admin/token':
     token=f'{len(cls.tokens)+1:032x}' if cls.mode=='uart' else 'a'*32
     cls.tokens.append(token);self.reply(200,json.dumps({'token':token}));return
    if self.path in ['/firmware','/admin']:self.reply(200,'{}');return
    if self.path=='/StartAp':self.reply(405,'{}');return
    self.reply(404,'{}')
   def do_POST(self):
    cls.writes+=1;cls.paths.append(self.path);body=self.rfile.read(int(self.headers['Content-Length']));cls.token_seen=self.headers.get('X-Growatt-CSRF')
    if cls.mode=='uart':
     fields=urllib.parse.parse_qs(body.decode())
     if self.path!='/postQueryModbus':self.reply(404,'Not found','text/plain');return
     if fields.get('operation')==['R']:
      self.reply(200,'Read 16b Input register 3171 impossible - not connected?','text/plain');return
     expected='Basic '+base64.b64encode(b'admin:'+b'A'*32).decode()
     if self.headers.get('Authorization')!=expected:self.reply(401,'Unauthorized','text/plain');return
     if cls.token_seen not in cls.tokens or cls.token_seen in cls.consumed:
      self.reply(403,'Forbidden','text/plain');return
     cls.consumed.add(cls.token_seen)
     reg=int(fields['reg'][0]);value=int(fields['val'][0]);fn=int(fields['function'][0]);count=2 if fn==16 else 1
     if reg==3067:
      cls.minimum_values.append(value)
      if value!=10:self.reply(403,'Forbidden','text/plain');return
     elif reg!=3038:self.reply(403,'Forbidden','text/plain');return
     seq=cls.payload['events'][-1][0]
     for offset,event,result in [(1,11,0),(2,12,226)]:
      cls.payload['events'].append([seq+offset,1200,event,4,fn,reg,count,result,0,0])
     message='Write Holding register pair 3038/3039 failed (Modbus error 0xE2)' if fn==16 else 'Write 16b Holding register 3067 failed (Modbus error 0xE2)'
     self.reply(200,message,'text/plain');return
    if cls.mode=='lost':self.close_connection=True;self.connection.shutdown(socket.SHUT_RDWR);self.connection.close();return
    self.reply(200,'{}')
   def log_message(self,*args):pass
  class Trap(BaseHTTPRequestHandler):
   def do_GET(self):
    cls.trap_hits+=1;self.send_response(200);self.send_header('Content-Length','0');self.end_headers()
   def log_message(self,*args):pass
  cls.trap_hits=0;cls.trap=ThreadingHTTPServer(('127.0.0.1',0),Trap);cls.trap_thread=threading.Thread(target=cls.trap.serve_forever,daemon=True);cls.trap_thread.start()
  cls.server=ThreadingHTTPServer(('127.0.0.1',0),Handler);cls.thread=threading.Thread(target=cls.server.serve_forever,daemon=True);cls.thread.start()
 @classmethod
 def tearDownClass(cls):cls.server.shutdown();cls.server.server_close();cls.thread.join();cls.trap.shutdown();cls.trap.server_close();cls.trap_thread.join()
 def setUp(self):type(self).writes=0;type(self).paths=[];type(self).requests=[];type(self).status_payload={'Mac':VALID['mac'],'Cnt':1};type(self).tokens=[];type(self).consumed=set();type(self).minimum_values=[];type(self).token_seen=None;type(self).mode='normal';type(self).trap_hits=0;type(self).content_type='application/json';type(self).payload=json.loads(json.dumps(VALID))
 def client(self):return AdminClient('http://127.0.0.1:'+str(self.server.server_port),CREDS)
 def test_auth_identity_and_single_action(self):
  with self.client() as c:
   c.verify_identity(VALID['mac'],VALID['build_id']);c.post_action('/postQueryModbus',b'operation=W','text/plain')
  self.assertEqual(self.writes,1);self.assertEqual(self.token_seen,'a'*32);self.assertTrue(all('?' not in x for x in self.paths))
 def test_wrong_identity_never_writes(self):
  with self.client() as c:
   with self.assertRaises(AdminClientError):c.verify_identity('02:00:00:00:00:01',VALID['build_id'])
   with self.assertRaises(AdminClientError):c.post_action('/postQueryModbus',b'operation=W','text/plain')
  self.assertEqual(self.writes,0)
  self.assertEqual(self.requests,[('/status',None,self.requests[0][2])])
 def test_public_identity_precedes_credentials_on_same_connection(self):
  with self.client() as c:c.verify_identity(VALID['mac'],VALID['build_id'])
  self.assertEqual([r[0] for r in self.requests],['/status','/__adapter_diag'])
  self.assertIsNone(self.requests[0][1]);self.assertIsNotNone(self.requests[1][1])
  self.assertEqual(self.requests[0][2],self.requests[1][2])
 def test_invalid_public_identity_never_receives_credentials(self):
  for payload in [{'Mac':1},{'Mac':'invalid'},{'Mac':'02:00:00:00:00:01'},[]]:
   type(self).status_payload=payload;type(self).requests=[]
   with self.client() as c:
    with self.assertRaises(AdminClientError):c.verify_identity(VALID['mac'],VALID['build_id'])
   self.assertEqual(len(self.requests),1);self.assertEqual(self.requests[0][:2],('/status',None))
 def test_invalid_public_counter_never_receives_credentials(self):
  for payload in [{'Mac':VALID['mac']},{'Mac':VALID['mac'],'Cnt':False},{'Mac':VALID['mac'],'Cnt':-1},{'Mac':VALID['mac'],'Cnt':2**32}]:
   type(self).status_payload=payload;type(self).requests=[]
   with self.client() as c:
    with self.assertRaises(AdminClientError):c.verify_identity(VALID['mac'],VALID['build_id'])
   self.assertEqual(len(self.requests),1);self.assertIsNone(self.requests[0][1])
 def test_redirect_is_never_followed(self):
  type(self).mode='redirect'
  with self.client() as c:
   with self.assertRaises(AdminClientError):c.get_diagnostic()
  self.assertEqual(self.paths,['/__adapter_diag']);self.assertEqual(self.trap_hits,0)
 def test_lost_reply_is_not_retried(self):
  with self.client() as c:
   c.verify_identity(VALID['mac'],VALID['build_id']);type(self).mode='lost'
   with self.assertRaises(AdminClientError):c.post_action('/postQueryModbus',b'operation=W','text/plain')
  self.assertEqual(self.writes,1)

 def test_truncated_body_is_a_transport_failure(self):
  from diagnostics import admin_client
  type(self).mode='truncated'
  with self.client() as c:
   with self.assertRaises(getattr(admin_client,'AdminTransportError',AdminClientError)):
    c.get_diagnostic()
   self.assertIsNone(c.connection)
  self.assertEqual(self.paths,['/__adapter_diag'])

 def test_eof_between_http_chunks_is_a_transport_failure(self):
  from diagnostics.admin_client import AdminTransportError
  type(self).mode='chunk-eof'
  with self.client() as c:
   with self.assertRaises(AdminTransportError):
    c.get_diagnostic()
   self.assertIsNone(c.connection)
  self.assertEqual(self.paths,['/__adapter_diag'])

 def test_transport_loss_is_distinct_from_bad_protocol(self):
  from diagnostics import admin_client
  transport_error=getattr(admin_client,'AdminTransportError',None)
  with self.client() as c:
   c.verify_identity(VALID['mac'],VALID['build_id']);type(self).mode='lost'
   with self.assertRaises(AdminClientError) as lost:
    c.post_action('/postQueryModbus',b'operation=W','text/plain')
   self.assertIs(type(lost.exception),transport_error)
   self.assertIsNone(c.connection)
  self.assertEqual(self.writes,1)
  for mode in ('bad-status', 'bad-chunk'):
   with self.subTest(mode=mode):
    type(self).mode=mode
    with self.client() as c:
     with self.assertRaises(AdminClientError) as bad:
      c.get_diagnostic()
     self.assertIs(type(bad.exception),AdminClientError)

 def test_cli_credentials_file_authenticates(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'devices.json';p.write_text(json.dumps({'schema':1,'devices':{'UsbTestboard':dict(CREDS),'Esp12FAdapter':{'username':'admin','password':'C'*32,'ap_password':'D'*32}}}));p.chmod(0o600)
   result=subprocess.run([sys.executable,'diagnostics/check_adapter_probe.py','--url','http://127.0.0.1:'+str(self.server.server_port),'--mac',VALID['mac'],'--build-id',VALID['build_id'],'--credentials-file',str(p),'--profile','UsbTestboard'],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertNotIn('A'*32,result.stdout+result.stderr)

 def test_wrong_json_content_type_fails_closed(self):
  type(self).content_type='text/plain'
  with self.client() as c:
   with self.assertRaises(AdminClientError):c.get_diagnostic()
 def test_portal_status_is_rejected_before_json_without_sending_credentials(self):
  type(self).mode='portal';type(self).content_type='text/plain'
  with self.client() as c:
   with self.assertRaisesRegex(AdminClientError,r'Unexpected public HTTP response \(status 404\)') as error:
    c.verify_identity(VALID['mac'],VALID['build_id'])
   self.assertIsNone(c.connection);self.assertFalse(c.verified)
  self.assertNotIn('Not found',str(error.exception))
  self.assertEqual(len(self.requests),1);self.assertEqual(self.requests[0][:2],('/status',None))
 def test_portal_diagnostic_is_rejected_before_json_and_closes_connection(self):
  type(self).mode='portal';type(self).content_type='text/plain'
  with self.client() as c:
   with self.assertRaisesRegex(AdminClientError,r'Unexpected diagnostic HTTP response \(status 404\)') as error:c.get_diagnostic()
   self.assertIsNone(c.connection);self.assertFalse(c.verified)
  self.assertNotIn('Not found',str(error.exception));self.assertEqual(self.paths,['/__adapter_diag'])
 def test_portal_token_is_rejected_before_json_without_action_retry(self):
  type(self).mode='portal';type(self).content_type='text/plain'
  with self.client() as c:
   with self.assertRaisesRegex(AdminClientError,r'Unexpected token HTTP response \(status 404\)') as error:c.get_token()
   self.assertIsNone(c.connection);self.assertFalse(c.verified)
  self.assertNotIn('Not found',str(error.exception));self.assertEqual(self.paths,['/admin/token']);self.assertEqual(self.writes,0)
 def test_wrong_mime_is_classified_before_decoding_even_with_valid_json(self):
  type(self).content_type='text/plain'
  with self.client() as c:
   with self.assertRaisesRegex(AdminClientError,r'Unexpected diagnostic HTTP response \(status 200\)'):c.get_diagnostic()
   self.assertIsNone(c.connection)
 def test_device_checker_is_readonly_by_default(self):
  type(self).payload['build_id']='secure-test-usb'
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'devices.json';p.write_text(json.dumps({'schema':1,'devices':{'UsbTestboard':dict(CREDS),'Esp12FAdapter':{'username':'admin','password':'C'*32,'ap_password':'D'*32}}}));p.chmod(0o600)
   from test_device_targets import inventory,write_fixture_identities
   write_fixture_identities(d)
   data=inventory();data['devices']['UsbTestboard'].update(url='http://127.0.0.1:'+str(self.server.server_port),build_id='secure-test-usb')
   target=Path(d)/'targets.json';data['credentials_file']=str(p);target.write_text(json.dumps(data));target.chmod(0o600)
   result=subprocess.run([sys.executable,'diagnostics/check_admin_device.py','--config',str(target),'--profile','UsbTestboard'],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertEqual(self.writes,0)
   for profile in ['Esp12FAdapter','UsbTestboard']:
    if profile=='UsbTestboard':
     data['devices'][profile]['mac']='02:00:00:00:00:03';target.write_text(json.dumps(data))
    type(self).requests=[]
    result=subprocess.run([sys.executable,'diagnostics/check_admin_device.py','--config',str(target),'--profile',profile,'--uart-test'],capture_output=True,text=True)
    self.assertNotEqual(result.returncode,0);self.assertEqual(self.writes,0)
    self.assertTrue(all(auth is None for path,auth,peer in self.requests))

 def test_usb_checker_exercises_exact_minimum_policy(self):
  type(self).mode='uart';type(self).payload['build_id']='secure-test-usb'
  with tempfile.TemporaryDirectory() as d:
   from test_device_targets import inventory,write_fixture_identities
   p=Path(d)/'devices.json';p.write_text(json.dumps({'schema':1,'devices':{'UsbTestboard':dict(CREDS),'Esp12FAdapter':{'username':'admin','password':'C'*32,'ap_password':'D'*32}}}));p.chmod(0o600)
   write_fixture_identities(d)
   data=inventory();data['devices']['UsbTestboard'].update(url='http://127.0.0.1:'+str(self.server.server_port),build_id='secure-test-usb');data['credentials_file']=str(p)
   target=Path(d)/'targets.json';target.write_text(json.dumps(data));target.chmod(0o600)
   result=subprocess.run([sys.executable,'diagnostics/check_admin_device.py','--config',str(target),'--profile','UsbTestboard','--uart-test'],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr)
   self.assertEqual(self.minimum_values,[9,11,10])
   cases=json.loads(result.stdout.splitlines()[0])['cases']
   for name in ['minimum SOC 9 rejected without UART','minimum SOC 11 rejected without UART','minimum SOC 10: real UART E2 without inverter']:
    self.assertTrue(any(row['test']==name and row['ok'] for row in cases),cases)

 def test_upload_preserves_dedicated_socket_budget(self):
  observed=[]
  class ObservedClient(AdminClient):
   def _request(self,method,*args,**kwargs):
    if method=='POST':observed.append(self.connection.sock.gettimeout())
    return super()._request(method,*args,**kwargs)
  with tempfile.TemporaryDirectory() as d:
   image=Path(d)/'firmware.bin';image.write_bytes(b'firmware')
   with ObservedClient('http://127.0.0.1:'+str(self.server.server_port),CREDS) as c:
    c.verify_identity(VALID['mac'],VALID['build_id']);c.upload_firmware(image)
    self.assertEqual(observed,[60.0]);self.assertEqual(c.connection.sock.gettimeout(),8.0)

 def test_duplicate_end_never_proves_uart_start(self):
  from test_device_targets import inventory,write_fixture_identities
  type(self).mode = 'uart'
  type(self).payload['build_id'] = 'secure-test-usb'

  class DuplicateEnd(list):

   def append(self, event):
    if event[5] == 3067 and event[2] == 11:
     event[2] = 12
     event[7] = 226
    super().append(event)
  type(self).payload['events'] = DuplicateEnd(self.payload['events'])
  with tempfile.TemporaryDirectory() as d:
   p = Path(d) / 'devices.json'
   p.write_text(json.dumps({'schema': 1, 'devices': {'UsbTestboard': dict(CREDS), 'Esp12FAdapter': {'username': 'admin', 'password': 'C' * 32, 'ap_password': 'D' * 32}}}))
   p.chmod(0o600)
   write_fixture_identities(d)
   data = inventory()
   data['devices']['UsbTestboard'].update(url='http://127.0.0.1:' + str(self.server.server_port), build_id='secure-test-usb')
   data['credentials_file'] = str(p)
   target = Path(d) / 'targets.json'
   target.write_text(json.dumps(data))
   target.chmod(0o600)
   result = subprocess.run([sys.executable, 'diagnostics/check_admin_device.py', '--config', str(target), '--profile', 'UsbTestboard', '--uart-test'], capture_output=True, text=True)
   self.assertEqual(self.minimum_values, [9, 11, 10])
   self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
