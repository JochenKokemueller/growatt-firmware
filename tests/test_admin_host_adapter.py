"""Exercise production AdminAccess against a host-only SDK API surface.

This models the SDK's persistent hostHeader and per-request collected headers;
it does not exercise a real HTTP parser, socket or hardware authentication.
"""
import shutil,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class AdminHostAdapterTests(unittest.TestCase):
 def test_valid_request_then_missing_host_is_rejected(self):
  with tempfile.TemporaryDirectory(prefix='growatt-host-header-') as d:
   folder=Path(d);src=folder/'src'
   shutil.copytree(ROOT/'SRC/ShineWiFi-ModBus',src,ignore=shutil.ignore_patterns('Config.h'))
   (src/'Config.h').write_text('#define UPDATE_USER "admin"\n#define UPDATE_PASSWORD "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"\n#define APPassword "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"\n#define HOSTNAME "growatt"\n')
   binary=folder/'host-adapter'
   result=subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DESP8266','-I'+str(ROOT/'tests/admin_adapter_support'),'-I'+str(src),str(src/'AdminAccess.cpp'),str(ROOT/'tests/test_admin_host_adapter.cpp'),'-o',str(binary)],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr)
   result=subprocess.run([str(binary)],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr)
if __name__=='__main__':unittest.main()
