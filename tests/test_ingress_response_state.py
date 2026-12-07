"""Exercise actual server dispatch loops and ESP8266 response framing on the host.

The network/clock API is an explicit host model; this does not replace the real
USB reproduction or physical flash acceptance. Request parsing invokes an early
401 just as the real upload authorization callback does.
"""
import http.client
import io
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
PREFIX=r'''
#include <string>
#include <memory>
#include <type_traits>
#include <cstdio>
#define F(x) x
#define FPSTR(x) x
#define DBGWS(...) ((void)0)
#define log_v(...) ((void)0)
#define CONTENT_LENGTH_UNKNOWN size_t(-1)
#define CONTENT_LENGTH_NOT_SET size_t(-2)
#define HTTP_MAX_SEND_WAIT 5000
#define HTTP_MAX_DATA_AVAILABLE_WAIT 5000
#define HTTP_MAX_DATA_WAIT 5000
#define HTTP_MAX_CLOSE_WAIT 2000
struct String: std::string {
 using std::string::string;using std::string::operator=;
 String(const std::string& value):std::string(value){}
 template<class T,typename std::enable_if<std::is_integral<T>::value,int>::type=0>
 String(T value):std::string(std::to_string(value)){}
};
inline String operator+(const String& value,int number){return std::string(value)+std::to_string(number);}
namespace mime {enum {html};struct Mime {const char* mimeType;};static const Mime mimeTable[]={{"text/html"}};}
static const char* Content_Length="Content-Length";
const char* responseCodeToString(int){return "Unauthorized";}
unsigned long millis(){return 100;}void yield(){}void delay(unsigned long){}
struct Client {bool live=true;int available(){return live?1:0;}bool connected(){return live;}
 operator bool(){return live;}void setTimeout(unsigned long){}void stop(){live=false;}bool isSSE(){return false;}};
using ClientType=Client;using NetworkClient=Client;
struct Server {Client accept(){return Client{};}bool hasClient(){return false;}bool hasClientData(){return false;}bool hasMaxPendingClients(){return false;}};
enum {HC_NONE,HC_WAIT_READ,HC_WAIT_CLOSE};
enum ClientFuture {CLIENT_REQUEST_CAN_CONTINUE,CLIENT_REQUEST_IS_HANDLED,CLIENT_MUST_STOP,CLIENT_IS_GIVEN};
struct Chain {template<class C,class F> void runChain(C&,F f){f();}};
class Harness {
public:
 Server _server;Client _currentClient;int _currentStatus=HC_WAIT_READ;
 bool _keepAlive=false,_nullDelay=false,_chunked=false,_corsEnabled=false;
 unsigned long _statusChange=0;size_t _contentLength=CONTENT_LENGTH_UNKNOWN;
 int _currentVersion=1,_responseCode=500;String _responseHeaders="X-Stale: previous-response\r\n";
 std::unique_ptr<int> _currentUpload,_currentRaw;Chain* _chain=nullptr;String wire;
 void sendHeader(const String&,const String&,bool=false);
 void _prepareHeader(String&,int,const char*,size_t);
 void _clearResponseHeaders(){_responseHeaders="";}
 bool _handleRequest(){return true;}
#ifdef MODEL32
 bool _parseRequest(Client&){_prepareHeader(wire,401,"text/plain",0);return false;}
#else
 ClientFuture _parseRequest(Client&){_prepareHeader(wire,401,"text/plain",0);return CLIENT_MUST_STOP;}
#endif
 void handleClient();
};
'''
SUFFIX=r'''
int main(int argc,char** argv){Harness server;if(argc>1&&argv[1][0]=='f')server._contentLength=777;server.handleClient();std::fwrite(server.wire.data(),1,server.wire.size(),stdout);}
'''
def method(text,start,end):
 return text[text.index(start):text.index(end,text.index(start))].replace('ESP8266WebServerTemplate<ServerType>::','Harness::').replace('WebServer::','Harness::')
def source(model32):
 esp=(ROOT/'lib/GrowattHttp8266/src/ESP8266WebServer-impl.h').read_text()
 headers=method(esp,'void ESP8266WebServerTemplate<ServerType>::sendHeader(', '\ntemplate <typename ServerType>')
 headers+=method(esp,'void ESP8266WebServerTemplate<ServerType>::_prepareHeader(', '\ntemplate <typename ServerType>')
 if model32:
  sdk=(ROOT/'lib/GrowattHttp32/src/WebServer.cpp').read_text()
  dispatch=method(sdk,'void WebServer::handleClient()', '\nvoid WebServer::close()')
 else:
  dispatch=method(esp,'void ESP8266WebServerTemplate<ServerType>::handleClient()', '\ntemplate <typename ServerType>')
 return PREFIX+headers+dispatch+SUFFIX
class ResponseSocket:
 def __init__(self,data):self.data=data
 def makefile(self,*args,**kwargs):return io.BytesIO(self.data)
class IngressResponseStateTests(unittest.TestCase):
 def check_server(self,model32):
  with tempfile.TemporaryDirectory(prefix='growatt-response-state-') as d:
   cpp=Path(d)/'state.cpp';binary=Path(d)/'state';cpp.write_text(source(model32))
   command=['g++','-std=c++17','-Wall','-Wextra','-Werror']+(['-DMODEL32'] if model32 else [])+[str(cpp),'-o',str(binary)]
   result=subprocess.run(command,capture_output=True,text=True);self.assertEqual(result.returncode,0,result.stdout+result.stderr)
   for prior in ['chunked','fixed']:
    with self.subTest(prior=prior):
     result=subprocess.run([str(binary),prior],capture_output=True);self.assertEqual(result.returncode,0)
     reply=http.client.HTTPResponse(ResponseSocket(result.stdout));reply.begin()
     self.assertEqual(reply.status,401)
     self.assertEqual(reply.getheader('Content-Length'),'0',result.stdout)
     self.assertIsNone(reply.getheader('Transfer-Encoding'))
     self.assertIsNone(reply.getheader('X-Stale'))
     self.assertEqual(reply.read(),b'')
 def test_esp8266_early_denial_has_fresh_response_state(self):self.check_server(False)
 def test_esp32_early_denial_has_fresh_response_state(self):self.check_server(True)
if __name__=='__main__':unittest.main()
