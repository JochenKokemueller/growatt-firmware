#pragma once
#include <Arduino.h>
#include <string>
#include <map>
#include <set>
#include <functional>
#include <vector>
class String:public std::string {public:using std::string::string;String(const std::string& s):std::string(s){}};
struct HostIP {String toString()const{return "192.0.2.10";}bool operator!=(const HostIP&)const{return false;}bool operator==(const HostIP&)const{return true;}};
class WiFiClient {public:std::string bytes;HostIP localIP()const{return {};};size_t write(const uint8_t* b,size_t n){bytes.append(reinterpret_cast<const char*>(b),n);return n;}};
enum HTTPMethod {HTTP_GET,HTTP_POST,HTTP_ANY};
enum HTTPAuthMethod {BASIC_AUTH};
constexpr int CONTENT_LENGTH_UNKNOWN=-1;
class ESP8266WebServer {
 std::set<std::string> collected_;std::map<std::string,String> headers_;WiFiClient client_;
 std::map<std::string,std::function<void()>> routes_;
 using Hook=std::function<int(const String&,const String&,WiFiClient*,void(*)())>;
 std::vector<Hook> hooks_;HTTPMethod method_=HTTP_GET;
public:
 using ContentTypeFunction=void(*)();
 enum {CLIENT_REQUEST_CAN_CONTINUE,CLIENT_MUST_STOP};
 int response=0;std::string body,type;std::map<std::string,std::string> responseHeaders;bool authorized=true;
 template<class F> void addHook(F f){hooks_.push_back(f);}
 template<class F> void on(const char* path,HTTPMethod,F f){routes_[path]=f;}
 void collectHeaders(const char** keys,size_t size){for(size_t i=0;i<size;++i)collected_.insert(keys[i]);}
 String header(const char* name)const{auto p=headers_.find(name);return collected_.count(name)&&p!=headers_.end()?p->second:String("");}
 bool hasHeader(const char* name)const{return header(name).length()!=0;}
 HTTPMethod method()const{return method_;}
 bool authenticate(const char*,const char*)const{return authorized;}
 WiFiClient& client(){return client_;}
 void sendHeader(const char* k,const char* v){responseHeaders[k]=v;}
 void setContentLength(int){}
 void send(int code,const char* t,const String& b){response=code;type=t;body=b;}
 void sendContent(const char* s){body+=s;}
 void requestAuthentication(HTTPAuthMethod,const char*){response=401;body="";}
 void request(const char* method,const char* path,const char* host="192.0.2.10",const char* origin=nullptr){
  response=0;body.clear();client_.bytes.clear();responseHeaders.clear();headers_.clear();
  if(host)headers_["Host"]=host;
  if(origin)headers_["Origin"]=origin;
  for(auto& hook:hooks_)if(hook(String(method),String(path),&client_,nullptr)==CLIENT_MUST_STOP){response=405;return;}
  method_=std::string(method)=="POST"?HTTP_POST:HTTP_GET;
  auto it=routes_.find(path);if(it==routes_.end()){response=404;return;}it->second();
 }
};
