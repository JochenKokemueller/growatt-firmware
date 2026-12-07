#pragma once
#include <string>
#include <map>
#include <set>
#include <cstdint>
class String:public std::string {
public:using std::string::string;String(const std::string& value):std::string(value){}
};
struct HostIP {String toString()const{return "192.0.2.10";}bool operator==(const HostIP&)const{return true;}bool operator!=(const HostIP&)const{return false;}};
struct HostClient {HostIP localIP()const{return {};};size_t write(const uint8_t*,size_t n){return n;}};
struct HostWiFi {HostIP localIP()const{return {};};HostIP softAPIP()const{return {};}};
inline HostWiFi WiFi;
inline uint32_t millis(){return 0;}
enum HTTPMethod {HTTP_GET,HTTP_POST};
enum HTTPAuthMethod {BASIC_AUTH};
class WiFiClient:public HostClient {};
class ESP8266WebServer {
 std::set<std::string> collected_;std::map<std::string,String> headers_;WiFiClient client_;
public:
 using ContentTypeFunction=void(*)();
 enum {CLIENT_REQUEST_CAN_CONTINUE,CLIENT_MUST_STOP};
 int response=0;String staleHost;
 template<class F> void addHook(F){}
 void collectHeaders(const char** keys,size_t size){for(size_t i=0;i<size;++i)collected_.insert(keys[i]);}
 void nextRequest(const char* host){headers_.clear();if(host){headers_["Host"]=host;staleHost=host;}response=0;}
 String hostHeader()const{return staleHost;}
 String header(const char* name)const{auto p=headers_.find(name);return collected_.count(name)&&p!=headers_.end()?p->second:String("");}
 bool hasHeader(const char* name)const{return header(name).length()!=0;}
 HTTPMethod method()const{return HTTP_GET;}
 bool authenticate(const char*,const char*)const{return true;}
 WiFiClient& client(){return client_;}
 void sendHeader(const char*,const char*){}
 void send(int code,const char*,const String&){response=code;}
 void requestAuthentication(HTTPAuthMethod,const char*){response=401;}
};
