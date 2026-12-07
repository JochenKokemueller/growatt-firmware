#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <utility>
#include <algorithm>
namespace growatt_http {
inline bool argumentsBounded(const std::string& query){
 unsigned count=query.empty()?0:1;
 for(char c:query)if((c=='&'||c==';')&&++count>32)return false;
 return true;
}
inline std::string lower(std::string s){for(char& c:s)if(c>='A'&&c<='Z')c+=32;return s;}
inline std::string trim(std::string s){const auto a=s.find_first_not_of(" \t"),b=s.find_last_not_of(" \t");return a==s.npos?std::string():s.substr(a,b-a+1);}
struct Request {
 std::string method,uri,query,body,boundary,type;
 std::vector<std::pair<std::string,std::string>> headers;
 size_t length=0;bool http11=false;
 std::string header(const char* key)const{for(const auto& h:headers)if(h.first==key)return h.second;return {};}
};
template<class IO> class Reader {
 IO& io_;uint32_t start_=0,last_=0,budget_=5000;size_t left_=size_t(-1);int error_=400;
public:
 explicit Reader(IO& io):io_(io){headers();}
 void headers(){start_=last_=io_.now();budget_=5000;left_=size_t(-1);error_=400;}
 void body(size_t length){start_=last_=io_.now();budget_=60000;left_=length;error_=400;}
 size_t left()const{return left_;}int error()const{return error_;}
 int get(){
  if(!left_)return -1;
  for(;;){
   if(uint32_t(io_.now()-start_)>=budget_||uint32_t(io_.now()-last_)>=5000){error_=408;return -1;}
   const int c=io_.read();if(c>=0){--left_;last_=io_.now();return c;}
   if(!io_.connected())return -1;
   io_.pause();
  }
 }
 int line(std::string& line,size_t max){
  line.clear();for(;;){const int c=get();if(c<0)return error_;
   if(c=='\r')return get()=='\n'?0:400;
   if(c=='\n'||c==0||(c<32&&c!='\t')||c>126)return 400;
   if(line.size()>=max)return 431;
   line+=char(c);
  }
 }
};
inline bool boundaryFrom(const std::string& raw,std::string& boundary){
 const auto semi=raw.find(';');if(lower(trim(raw.substr(0,semi)))!="multipart/form-data"||semi==raw.npos)return false;
 const auto param=trim(raw.substr(semi+1));if(param.compare(0,9,"boundary="))return false;
 boundary=param.substr(9);if(boundary.size()>=2&&boundary.front()=='"'&&boundary.back()=='"')boundary=boundary.substr(1,boundary.size()-2);
 if(boundary.empty()||boundary.size()>70)return false;
 for(char c:boundary)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||std::strchr("'()+_,-./:=?",c)))return false;
 return true;
}
template<class IO> int readHeaders(Reader<IO>& r,Request& q){
 q=Request{};r.headers();std::string line;int rc=r.line(line,1024);if(rc)return rc;
 const auto a=line.find(' '),b=line.find(' ',a==line.npos?0:a+1);if(a==line.npos||b==line.npos)return 400;
 q.method=line.substr(0,a);if(q.method!="GET"&&q.method!="POST")return 405;
 const auto version=line.substr(b+1);if(version!="HTTP/1.1"&&version!="HTTP/1.0")return 400;q.http11=version=="HTTP/1.1";
 const auto target=line.substr(a+1,b-a-1);if(target.empty()||target[0]!='/'||target.find('#')!=target.npos)return 400;
 for(unsigned char c:target)if(c<=32||c>126)return 400;
 const auto query=target.find('?');q.uri=target.substr(0,query);if(query!=target.npos)q.query=target.substr(query+1);
 size_t total=line.size()+2;bool hasLength=false;
 for(;;){rc=r.line(line,512);if(rc)return rc;total+=line.size()+2;if(total>4096)return 431;if(line.empty())break;
  if(q.headers.size()>=32)return 431;
  const auto colon=line.find(':');if(colon==line.npos||colon==0)return 400;
  const auto key=lower(line.substr(0,colon)),value=trim(line.substr(colon+1));
  for(char c:key)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return 400;
  for(const auto& h:q.headers)if(h.first==key)return 400;
  if(key=="transfer-encoding"||key=="expect"||key=="content-encoding")return 400;
  if(key=="content-length"){
   if(value.empty())return 400;
   for(char c:value){if(c<'0'||c>'9')return 400;if(q.length>(2099200u-size_t(c-'0'))/10)return 413;q.length=q.length*10+size_t(c-'0');}
   hasLength=true;
  }
  q.headers.emplace_back(key,value);
 }
 if(q.header("host").empty())return 400;
 if(q.method=="POST"&&!hasLength)return 411;
 if(q.method=="GET"&&q.length)return 400;
 const auto raw=q.header("content-type");q.type=lower(trim(raw.substr(0,raw.find(';'))));
 if(q.type.compare(0,10,"multipart/")==0&&!boundaryFrom(raw,q.boundary))return 415;
 return 0;
}
template<class IO,class Start,class Data,class End> int readBody(Reader<IO>& r,Request& q,Start start,Data data,End end){
 r.body(q.length);
 if(q.boundary.empty()){
  if(q.length>2048)return 413;
  if(q.length&&q.type!="text/plain"&&q.type!="application/x-www-form-urlencoded")return 415;
  q.body.reserve(q.length);while(r.left()){const int c=r.get();if(c<0)return r.error();q.body+=char(c);}return 0;
 }
 std::string line;int rc=r.line(line,72);if(rc||line!="--"+q.boundary)return rc?rc:400;
 bool disposition=false,contentType=false;size_t total=0;unsigned fields=0;
 for(;;){rc=r.line(line,512);if(rc)return rc;total+=line.size()+2;if(total>1024||++fields>8)return 431;if(line.empty())break;
  const auto colon=line.find(':');if(colon==line.npos)return 400;
  const auto key=lower(line.substr(0,colon)),value=trim(line.substr(colon+1));
  if(key=="content-disposition"&&!disposition){
   const std::string prefix="form-data; name=\"firmware\"; filename=\"";
   if(value.compare(0,prefix.size(),prefix)||value.size()<=prefix.size()+1||value.back()!='"'||value.size()>prefix.size()+129)return 400;
   for(size_t i=prefix.size();i+1<value.size();++i)if(value[i]<32||value[i]>126||value[i]=='"'||value[i]=='\\'||value[i]=='/')return 400;
   disposition=true;
  }else if(key=="content-type"&&!contentType){if(lower(value)!="application/octet-stream")return 415;contentType=true;}
  else return 400;
 }
 if(!disposition)return 400;
 const std::string marker="\r\n--"+q.boundary,trailer=marker+"--\r\n";
 if(r.left()<=trailer.size())return 400;
 size_t remaining=r.left()-trailer.size();start(remaining);
 uint8_t buffer[1024];size_t used=0,matched=0;
 while(remaining--){const int c=r.get();if(c<0)return r.error();
  // An internal delimiter would introduce another MIME part or an early end.
  if(c==marker[matched]){if(++matched==marker.size())return 400;}else matched=c==marker[0]?1:0;
  buffer[used++]=uint8_t(c);if(used==sizeof(buffer)){data(buffer,used);used=0;}
 }
 if(used)data(buffer,used);
 for(char expected:trailer){const int c=r.get();if(c<0)return r.error();if(c!=expected)return 400;}
 if(r.left())return 400;
 end();return 0;
}
} // namespace growatt_http
