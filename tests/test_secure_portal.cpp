#include "SecurePortalPolicy.h"
#include "PortalReconnect.h"
#include <cassert>
#include <string>
#include <cstdio>
static void test_portal_deny_before_admin_setup(){AdminRequest r{"GET","192.168.4.1",nullptr,nullptr,false,true,true};assert(adminRequestPolicy(r,AdminUse::View,"192.168.4.1","Growatt")==AdminResult::Unauthorized);}
static void test_portal_sta_socket_denied(){AdminRequest r{"POST","192.168.4.1",nullptr,nullptr,true,true,false};assert(adminRequestPolicy(r,AdminUse::Mutate,"192.168.4.1","Growatt")==AdminResult::Forbidden);}
static void test_portal_upload_routes_never_upload(){for(const char* p:{"/u","/update","/erase","/restart","/not-found"})for(const char* m:{"GET","POST","TRACE"})assert(portalRoute(m,p,true)==PortalRoute::Denied);}
static void test_wifi_get_cannot_save(){assert(portalRoute("GET","/wifisave",false)==PortalRoute::WrongMethod);assert(portalRoute("POST","/wifisave",false)==PortalRoute::SaveWifi);}
static void test_wifi_post_requires_token(){AdminToken t;assert(!t.consume("",0));uint8_t b[16]={1};std::string value=t.issue(b,0);assert(t.consume(value.c_str(),1));assert(!t.consume(value.c_str(),1));}
static void test_observer_cannot_replace_guard(){assert(portalRoute("GET","/__bench",true)==PortalRoute::Bench);assert(portalRoute("POST","/__bench",true)==PortalRoute::WrongMethod);assert(portalRoute("GET","/u",true)==PortalRoute::Denied);}
static void test_fields_are_length_aware_and_unique(){
 auto accept=[](const char*,size_t,const char*,size_t){return true;};
 for(const std::string body:{"s=home&p=passphrase","p=&s=home"})assert(parsePortalForm(body.data(),body.size(),accept));
 for(const std::string body:{"s=home&s=evil","s=home&unknown","s=home&","=value"})assert(!parsePortalForm(body.data(),body.size(),accept));
 const std::string nul("s=abc\0evil",10);assert(!parsePortalForm(nul.data(),nul.size(),accept));
 std::string out;assert(decodePortalValue("a+b%26c",7,out,32)&&out=="a b&c");assert(!decodePortalValue("x%00y",5,out,32));assert(!decodePortalValue("%zz",3,out,32));assert(!decodePortalValue("%1",2,out,32));assert(!decodePortalValue("long",4,out,3));
 assert(validWifiPassword(""));assert(!validWifiPassword("short"));assert(validWifiPassword("passphrase"));assert(validWifiPassword(std::string(64,'a').c_str()));assert(!validWifiPassword(std::string(64,'z').c_str()));
}
static void test_portal_close_can_finish_reconnect(){
 struct Server{unsigned stopped=0,begun=0;void stop(){++stopped;}void begin(){++begun;}} s;
 unsigned restarted=0;
 assert(!reconnectWithPortal(s,[](){return false;},[&](){++restarted;}));assert(s.stopped==1&&s.begun==0&&restarted==1);
 assert(reconnectWithPortal(s,[](){return true;},[&](){++restarted;}));assert(s.stopped==2&&s.begun==1&&restarted==1);
}
int main(){test_portal_close_can_finish_reconnect();test_portal_deny_before_admin_setup();test_portal_sta_socket_denied();test_portal_upload_routes_never_upload();test_wifi_get_cannot_save();test_wifi_post_requires_token();test_observer_cannot_replace_guard();test_fields_are_length_aware_and_unique();puts("PASS: 8 secure portal policy/reconnect groups; no builtin upload dispatch; strict form fields");}
