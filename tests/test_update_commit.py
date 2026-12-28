"""Compile the actual updater end() body against an explicit host API model.

Flash-buffer failure and boot-command writes are injected/observed here; this
is not an actual SPI flash or reboot acceptance test.
"""
import argparse,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
PREFIX=r'''
#include <string>
#include <cstring>
#include <strings.h>
#include <cstdint>
#include <memory>
#include <algorithm>
#include <cstdio>
#define U_FLASH 0
#define U_FS 1
#define ACTION_COPY_RAW 1
#define UPDATE_ERROR_NO_DATA 2
#define UPDATE_ERROR_SIGN 3
#define UPDATE_ERROR_OOM 4
#define UPDATE_ERROR_MD5 5
struct Hash {void begin(){}void add(const void*,size_t){}void end(){}};
struct Verify {uint32_t length(){return 0;}bool verify(Hash*,const void*,uint32_t){return true;}};
struct FakeESP {bool flashRead(uint32_t,void*,size_t){return true;}} ESP;
struct MD5 {void calculate(){}std::string toString(){return "";}};
struct eboot_command {int action;uint32_t args[3];};
static int bootMarks=0;void eboot_command_write(eboot_command*){++bootMarks;}
struct VerifiedUpdaterClass {
 size_t _size=8192,_bufferLen=17;uint32_t _startAddress=0x10000,_currentAddress=0x11000;bool error=false,failWrite=false;
 Verify* _verify=nullptr;Hash* _hash=nullptr;std::string _target_md5;MD5 _md5;int _command=U_FLASH;
 void _reset(){_size=0;_bufferLen=0;}
 size_t progress(){return _currentAddress-_startAddress;}
 bool isFinished(){return progress()==_size;}bool hasError(){return error;}void _setError(int){error=true;}
 bool _writeBuffer(){if(failWrite){error=true;_currentAddress=_startAddress+_size;return false;}_currentAddress+=_bufferLen;_bufferLen=0;return true;}
 bool _verifyEnd(){return true;}bool end(bool);
};
'''
SUFFIX=r'''
int main(){
 VerifiedUpdaterClass failed;failed.failWrite=true;bool result=failed.end(true);
 if(result||bootMarks){puts("FAIL: final flash-buffer error activates a boot copy command");return 1;}
 VerifiedUpdaterClass ok;if(!ok.end(true)||bootMarks!=1){puts("FAIL: valid end does not commit exactly once");return 1;}
 VerifiedUpdaterClass prior;prior.error=true;if(prior.end(true)||bootMarks!=1){puts("FAIL: prior error commits");return 1;}
 puts("PASS: actual updater end rejects final buffer failure before boot mark");
}
'''
def run(source):
 text=Path(source).read_text().replace('UpdaterClass::','VerifiedUpdaterClass::') if Path(source).name=='Updater.cpp' else Path(source).read_text()
 a=text.index('bool VerifiedUpdaterClass::end(');b=text.index('bool VerifiedUpdaterClass::_writeBuffer',a)
 with tempfile.TemporaryDirectory(prefix='growatt-update-commit-') as d:
  cpp=Path(d)/'end.cpp';binary=Path(d)/'end';cpp.write_text(PREFIX+text[a:b]+SUFFIX)
  compile=subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(binary)],capture_output=True,text=True)
  if compile.returncode:return compile
  return subprocess.run([str(binary)],capture_output=True,text=True)
class UpdateCommitTests(unittest.TestCase):
 def test_final_buffer_failure_never_commits(self):
  result=run(ROOT/'SRC/ShineWiFi-ModBus/VerifiedUpdater.cpp');self.assertEqual(result.returncode,0,result.stdout+result.stderr)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--source',type=Path);args=p.parse_args()
 if args.source:
  result=run(args.source);print(result.stdout+result.stderr,end='');raise SystemExit(result.returncode)
 unittest.main(argv=[__file__])
