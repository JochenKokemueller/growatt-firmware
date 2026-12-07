#include "BoundedHttp.h"
#include <cassert>
#include <cstdio>
struct IO {std::string bytes;size_t p=0;uint32_t t=0;bool live=false;int read(){return p<bytes.size()?uint8_t(bytes[p++]):-1;}bool connected(){return live||p<bytes.size();}uint32_t now(){return t;}void pause(){++t;}};
static std::string header(const std::string& extra="",const std::string& body=""){return "POST /firmware HTTP/1.1\r\nHost: growatt\r\n"+extra+"\r\n"+body;}
int main(){
 using namespace growatt_http;
 assert(argumentsBounded(""));assert(argumentsBounded(std::string(31,'&')));
 assert(argumentsBounded(std::string(31,';')));
 assert(!argumentsBounded(std::string(32,'&')));
 assert(!argumentsBounded(std::string(32,';')));
 for(const auto& extra:{std::string("Host: evil\r\n"),std::string("Content-Length: 1\r\nContent-Length: 1\r\n"),std::string("Transfer-Encoding: chunked\r\n"),std::string("Content-Length: -1\r\n"),std::string("Content-Length: 9999999999999999999999\r\n")}){IO io{header(extra)};Reader<IO> r(io);Request q;assert(readHeaders(r,q)!=0);}
 {IO io{"GET /admin HTTP/1.1\r\n\r\n"};Reader<IO> r(io);Request q;assert(readHeaders(r,q)==400);}
 {IO io{"GET /status HTTP/1.1\r\nHost: growatt\r\n\r\nGET /admin HTTP/1.1\r\n\r\n"};Reader<IO> r(io);Request q;assert(readHeaders(r,q)==0);assert(readHeaders(r,q)==400);}
 {IO io{"GET /"+std::string(2000,'x')+" HTTP/1.1\r\nHost: growatt\r\n\r\n"};Reader<IO> r(io);Request q;assert(readHeaders(r,q)==431);}
 {IO io;io.live=true;Reader<IO> r(io);Request q;assert(readHeaders(r,q)==408);assert(io.t<=5001);}
 const std::string file="firmware-data",prefix="--b\r\nContent-Disposition: form-data; name=\"firmware\"; filename=\"firmware.bin\"\r\nContent-Type: application/octet-stream\r\n\r\n",tail="\r\n--b--\r\n";
 auto run=[&](std::string body,long adjust,bool auth,bool live){IO io{header("Content-Type: multipart/form-data; boundary=b\r\nContent-Length: "+std::to_string(long(body.size())+adjust)+"\r\n",body)};io.live=live;Reader<IO> r(io);Request q;int rc=readHeaders(r,q);int start=0,end=0;std::string received;if(!rc&&auth)rc=readBody(r,q,[&](size_t){++start;},[&](const uint8_t* b,size_t n){received.append(reinterpret_cast<const char*>(b),n);},[&](){++end;});if(!auth)assert(start==0&&end==0);if(!rc&&auth){assert(start==1&&end==1);assert(received==file);}else assert(end==0);return rc;};
 assert(run(prefix+file+tail,0,true,false)==0);
 assert(run(prefix+file+tail,1,true,false)!=0);assert(run(prefix+file+tail,-1,true,false)!=0);
 assert(run(prefix+file+tail+"extra",0,true,false)!=0);
 assert(run(prefix+file+"\r\n--b\r\nContent-Disposition: form-data; name=\"x\"\r\n\r\nv"+tail,0,true,false)!=0);
 assert(run(prefix+file,0,true,false)!=0);assert(run(prefix+file+tail,0,false,false)==0);
 std::string fields="--b\r\nContent-Disposition: form-data; name=\"x\"\r\n\r\nv";assert(run(fields+tail,0,true,false)!=0);
 assert(run(prefix+file+tail,1,true,true)!=0);
 {IO io{header("Content-Type: text/plain\r\nContent-Length: 2049\r\n",std::string(2049,'a'))};Reader<IO> r(io);Request q;assert(readHeaders(r,q)==0);assert(readBody(r,q,[](size_t){},[](const uint8_t*,size_t){},[](){})==413);}
 puts("PASS: bounded HTTP headers, exact framing, single-part upload, abort and ingress limits");
}
