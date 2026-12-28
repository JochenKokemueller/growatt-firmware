"""Validate secure derivation and force a real private compiler failure."""
import json,shutil,subprocess,sys,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from diagnostics.build_secure_adapter import derive_configuration
class SecureConfigurationTests(unittest.TestCase):
 def test_private_build_freezes_and_restricts_project_libraries(self):
  from diagnostics.build_adapter_probe import copy_public_libraries
  with tempfile.TemporaryDirectory() as d:
   root=Path(d)/'repo';source=root/'lib/Common/src';source.mkdir(parents=True);(source/'file.h').write_text('public code')
   private=Path(d)/'private';private.mkdir(mode=0o700)
   hashes=copy_public_libraries(root,private/'lib')
   self.assertEqual(set(hashes),{'Common/src/file.h'})
   self.assertEqual((private/'lib/Common/src/file.h').read_text(),'public code')
   for p in (private/'lib').rglob('*'):self.assertEqual(p.stat().st_mode&0o077,0)
   self.assertEqual((private/'lib').stat().st_mode&0o077,0)
   (source/'link.h').symlink_to(source/'file.h')
   with self.assertRaises(ValueError):copy_public_libraries(root,private/'invalid-lib')
 def test_only_credentials_and_debug_defines_change(self):
  source=(ROOT/'SRC/ShineWiFi-ModBus/Config.h.example').read_bytes();entry={'username':'admin','password':'A'*32,'ap_password':'B'*32};out=derive_configuration(source,entry)
  self.assertIn(b'#define UPDATE_PASSWORD "'+b'A'*32+b'"',out);self.assertIn(b'#define APPassword "'+b'B'*32+b'"',out)
  self.assertNotIn(b'\n#define ENABLE_WEB_DEBUG',out);self.assertIn(b'#define HOSTNAME',out)
  self.assertEqual(source,(ROOT/'SRC/ShineWiFi-ModBus/Config.h.example').read_bytes())
 def test_private_build_cli_requires_credentials(self):
  result=subprocess.run([sys.executable,str(ROOT/'diagnostics/build_adapter_probe.py'),'--profile','UsbTestboard','--build-id','diag-no-credentials'],capture_output=True,text=True)
  self.assertEqual(result.returncode,2);self.assertIn('--credentials-file',result.stderr)
 def test_missing_macros_and_unsafe_values_rejected(self):
  with self.assertRaises(ValueError):derive_configuration(b'',{'username':'admin','password':'A'*32,'ap_password':'B'*32})
  with self.assertRaises(ValueError):derive_configuration((ROOT/'SRC/ShineWiFi-ModBus/Config.h.example').read_bytes(),{'username':'bad"name','password':'A'*32,'ap_password':'B'*32})
def compiler_privacy():
 with tempfile.TemporaryDirectory(prefix='secure-privacy-',dir=ROOT/'.build-logs') as folder:
  fixture=Path(folder);shutil.copytree(ROOT/'diagnostics',fixture/'diagnostics');shutil.copytree(ROOT/'SRC',fixture/'SRC',ignore=shutil.ignore_patterns('Config.h'))
  shutil.copytree(ROOT/'lib',fixture/'lib')
  config=fixture/'SRC/ShineWiFi-ModBus/Config.h';config.write_bytes((ROOT/'SRC/ShineWiFi-ModBus/Config.h.example').read_bytes()+b'\n#error "prefix\\"SECURE_SUFFIX"\n#error "xy"\n');before=config.read_bytes();shutil.copyfile(ROOT/'platformio.ini',fixture/'platformio.ini')
  for name in ['.venv','.platformio']:(fixture/name).symlink_to(ROOT/name,target_is_directory=True)
  (fixture/'.pio').mkdir();(fixture/'.pio/libdeps').symlink_to(ROOT/'.pio/libdeps',target_is_directory=True)
  private=fixture/'firmware-private';private.mkdir(mode=0o700);creds=private/'devices.json';creds.write_text(json.dumps({'schema':1,'devices':{'UsbTestboard':{'username':'admin','password':'A'*32,'ap_password':'B'*32},'Esp12FAdapter':{'username':'admin','password':'C'*32,'ap_password':'D'*32}}}));creds.chmod(0o600)
  (fixture/'.gitignore').write_text('.venv/\n.platformio/\n.pio/\nfirmware-private/\n.build-logs/\n__pycache__/\nSRC/ShineWiFi-ModBus/Config.h\n')
  subprocess.run(['git','init','-q',str(fixture)],check=True);subprocess.run(['git','-C',str(fixture),'add','.'],check=True);subprocess.run(['git','-C',str(fixture),'-c','user.name=Build Test','-c','user.email=build-test@example.invalid','commit','-qm','Synthetische Secure-Buildprüfung'],check=True)
  result=subprocess.run([sys.executable,str(fixture/'diagnostics/build_secure_adapter.py'),'--profile','UsbTestboard','--build-id','secure-privacy-test','--credentials-file',str(creds)],capture_output=True,text=True)
  summary=private/'adapter-probe-UsbTestboard-secure-privacy-test/build.json';assert summary.exists(),'Real compiler must produce build summary';meta=json.loads(summary.read_text());assert result.returncode!=0 and meta['exit_code']!=0
  raw=summary.parent/'compiler-private.log';assert 'SECURE_SUFFIX' in raw.read_text(),'Real compiler error missing';public=result.stdout+result.stderr+summary.read_text();assert 'SECURE_SUFFIX' not in public and '#error "xy"' not in public and 'A'*32 not in public
  assert config.read_bytes()==before
  for path in summary.parent.rglob('*'):assert path.stat().st_mode&0o077==0,str(path.relative_to(summary.parent))
  assert (summary.parent/'src').stat().st_mode&0o077==0
 print('PASS: real secure compiler failure keeps credentials private and every artifact restricted')
if __name__=='__main__':
 result=unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(SecureConfigurationTests))
 if not result.wasSuccessful():raise SystemExit(1)
 compiler_privacy()
