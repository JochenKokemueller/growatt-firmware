"""Force AP teardown before a queued reply drains through actual portal code.

The transport is an explicit host model with delayed body delivery. The actual
close branch and parameter-reply tail are extracted unchanged. Real USB capture
separately reproduced Content-Length13 with zero body bytes before AP shutdown.
"""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
PREFIX=r'''
#include <string>
#include <functional>
#include <cstdio>
struct Transport {
 std::string queued,delivered;bool closed=false;
 void stop(){delivered+=queued;queued.clear();}
 void shutdown(){closed=true;queued.clear();}
};
struct Server {Transport& transport;void send(int,const char*,const char* body){transport.queued=body;}Transport& client(){return transport;}};
struct Manager {Transport& transport;void stopConfigPortal(){transport.shutdown();}};
enum class PortalRoute {Close};
struct ActualPortal {
 Manager* manager_;std::function<void()> saveParams_;
 void close(Server& s){PortalRoute route=PortalRoute::Close;
'''
MIDDLE=r'''
 }
 void params(Server& s){
'''
SUFFIX=r'''
 }
};
int main(int argc,char** argv){
 Transport transport;Server server{transport};Manager manager{transport};ActualPortal portal{&manager,[&](){transport.shutdown();}};
 const bool params=argc>1&&argv[1][0]=='p';
 if(params)portal.params(server);else portal.close(server);
 const std::string expected=params?"Parameters saved":"Portal closed";
 if(transport.delivered!=expected||!transport.closed){puts("FAIL: portal teardown lost the queued response body");return 1;}
 puts("PASS: actual portal response delivered before AP teardown/restart callback");
}
'''
def actual_source():
 text=(ROOT/'SRC/ShineWiFi-ModBus/SecurePortal.cpp').read_text()
 a=text.index('if(route==PortalRoute::Close)');b=text.index('}',a)+1
 close=text[a:b]
 a=text.index('s.send(200,"text/plain","Parameters saved");');b=text.index('\n}',a)
 return PREFIX+close+MIDDLE+text[a:b]+SUFFIX
class PortalReplyCompletionTests(unittest.TestCase):
 def check_reply(self,kind):
  with tempfile.TemporaryDirectory(prefix='growatt-portal-reply-') as d:
   cpp=Path(d)/'reply.cpp';binary=Path(d)/'reply';cpp.write_text(actual_source())
   compiled=subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror',str(cpp),'-o',str(binary)],capture_output=True,text=True);self.assertEqual(compiled.returncode,0,compiled.stdout+compiled.stderr)
   result=subprocess.run([str(binary),kind],capture_output=True,text=True);self.assertEqual(result.returncode,0,result.stdout+result.stderr)
 def test_close_response_precedes_ap_shutdown(self):self.check_reply('close')
 def test_parameter_response_precedes_restart_callback(self):self.check_reply('params')
if __name__=='__main__':unittest.main()
