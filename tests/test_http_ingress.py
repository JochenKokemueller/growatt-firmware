"""Host checks of the common production parser and complete BIN validator."""
import subprocess,tempfile,unittest
from pathlib import Path
from http_image_fixture import valid_image
ROOT=Path(__file__).resolve().parents[1]
class HttpIngressTests(unittest.TestCase):
 def test_common_parser_and_complete_image(self):
  with tempfile.TemporaryDirectory(prefix='growatt-ingress-') as d:
   folder=Path(d);fixture=folder/'image.bin';fixture.write_bytes(valid_image())
   for name in ['http_ingress','esp8266_image','aligned_image_read']:
    binary=folder/name
    compile=subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(ROOT/'lib/GrowattHttpCommon/src'),str(ROOT/'tests'/('test_'+name+'.cpp')),'-o',str(binary)],capture_output=True,text=True)
    self.assertEqual(compile.returncode,0,compile.stdout+compile.stderr)
    result=subprocess.run([str(binary)]+([str(fixture)] if name=='esp8266_image' else []),capture_output=True,text=True)
    self.assertEqual(result.returncode,0,result.stdout+result.stderr)
if __name__=='__main__':unittest.main()
