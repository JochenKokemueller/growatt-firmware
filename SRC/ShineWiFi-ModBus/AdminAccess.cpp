#include "Config.h"
#include "AdminAccess.h"
#if defined(ESP8266)
extern "C" {
#include <user_interface.h>
}
#elif defined(ESP32)
#include <esp_random.h>
#endif
bool AdminAccess::enabled(){return adminCredentialsEnabled(UPDATE_USER,UPDATE_PASSWORD,APPassword);}
void AdminAccess::tick(){token_.expire(millis());}
void AdminAccess::headers(AdminServer& s){
 s.sendHeader("Cache-Control","no-store");s.sendHeader("X-Content-Type-Options","nosniff");s.sendHeader("X-Frame-Options","DENY");
}
void AdminAccess::attach(AdminServer& s,bool portal){
 const char* names[]={"Host","Content-Type","Content-Length","Origin","X-Growatt-CSRF"};s.collectHeaders(names,size_t{5});
#if defined(ESP8266)
 s.addHook([portal](const String& method,const String& path,WiFiClient* client,AdminServer::ContentTypeFunction){
  const bool protectedPath=portal||path=="/admin"||path=="/admin/token"||path=="/StartAp"||path=="/firmware"||path=="/postQueryModbus"||path=="/__adapter_diag"||path=="/__bench";
  if(protectedPath&&method!="GET"&&method!="POST"){
   static const char reply[]="HTTP/1.1 405 Method Not Allowed\r\nConnection: close\r\nContent-Type: text/plain\r\nContent-Length: 18\r\n\r\nMethod not allowed";
   client->write(reinterpret_cast<const uint8_t*>(reply),sizeof(reply)-1);return AdminServer::CLIENT_MUST_STOP;
  }
  return AdminServer::CLIENT_REQUEST_CAN_CONTINUE;
 });
#else
 (void)portal;
#endif
}
bool AdminAccess::require(AdminServer& s,AdminUse use,bool portal){
 headers(s);
 if(portal&&s.client().localIP()!=WiFi.softAPIP()){s.send(403,"text/plain","Forbidden");return false;}
 if(!enabled()){s.send(503,"text/plain","Administration disabled: configure unique credentials");return false;}
 const String host=s.header("Host"),origin=s.header("Origin"),token=s.header("X-Growatt-CSRF");
 if(host.length()!=std::strlen(host.c_str())||origin.length()!=std::strlen(origin.c_str())||token.length()!=std::strlen(token.c_str())){s.send(403,"text/plain","Forbidden");return false;}
 const char* method=s.method()==HTTP_GET?"GET":s.method()==HTTP_POST?"POST":"OTHER";
 const String ip=(portal?WiFi.softAPIP():WiFi.localIP()).toString();
 AdminRequest request{method,host.c_str(),s.hasHeader("Origin")?origin.c_str():nullptr,token.c_str(),s.authenticate(UPDATE_USER,UPDATE_PASSWORD),portal,portal&&s.client().localIP()==WiFi.softAPIP()};
 const AdminResult result=adminRequestPolicy(request,use,ip.c_str(),HOSTNAME);
 if(result==AdminResult::Unauthorized){s.requestAuthentication(BASIC_AUTH,"Growatt administration");return false;}
 if(result==AdminResult::MethodNotAllowed){s.send(405,"text/plain","Method not allowed");return false;}
 if(result!=AdminResult::Allow||(use==AdminUse::Mutate&&!token_.consume(token.c_str(),millis()))){s.send(403,"text/plain","Forbidden");return false;}
 return true;
}
void AdminAccess::sendToken(AdminServer& s,bool portal){
 if(!require(s,AdminUse::Token,portal))return;
 uint8_t random[16];
#if defined(ESP8266)
 if(os_get_random(random,sizeof(random))!=0){s.send(503,"text/plain","Random source unavailable");return;}
#else
 esp_fill_random(random,sizeof(random));
#endif
 s.send(200,"application/json",String("{\"token\":\"")+token_.issue(random,millis())+"\"}");
}
