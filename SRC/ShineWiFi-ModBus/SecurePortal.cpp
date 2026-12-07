#include "SecurePortal.h"
#include "SecurePortalPolicy.h"
#include "AdminUpload.h"
#include <vector>
#include <utility>
class PortalHandler final:public AdminHandler {
 SecurePortal& portal_;
public:
 explicit PortalHandler(SecurePortal& portal):portal_(portal){}
#if defined(ESP8266)
 bool canHandle(HTTPMethod,const String&)override{return true;}
 bool canUpload(const String&)override{return false;}
#else
 bool canHandle(AdminServer&,HTTPMethod,const String&)override{return true;}
 bool canUpload(AdminServer&,const String&)override{return false;}
#endif
 bool handle(AdminServer& server,HTTPMethod,const String&)override{portal_.handle(server);return true;}
};
static String escaped(const char* raw){
 String out;if(!raw)return out;for(const char* p=raw;*p;++p){switch(*p){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '"':out+="&quot;";break;case '\'':out+="&#39;";break;default:out+=*p;}}
 return out;
}
void SecurePortal::install(WiFiManager& manager,AdminAccess& access,std::function<void()> saveParams){
 manager_=&manager;access_=&access;saveParams_=saveParams;
 manager.setWebServerCallback([this](){
  auto& server=*manager_->server;access_->attach(server,true);
  server.addHandler(new PortalHandler(*this));
  if(created_)created_(server); // Append-only observations cannot precede the guard.
 });
}
void SecurePortal::page(AdminServer& s,const String& body){
 const String html=String(F("<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><title>Growatt configuration</title></head><body><h1>Growatt configuration</h1><p><a href=\"/0wifi\">Configure WiFi</a> | <a href=\"/param\">Parameters</a></p>"))+body+F("<button id=\"close\">Close portal</button><pre id=\"result\"></pre><script>async function submit(path,body){const output=document.querySelector('#result');try{const tr=await fetch('/admin/token',{cache:'no-store',credentials:'same-origin'});if(!tr.ok)throw Error();const token=(await tr.json()).token;const r=await fetch(path,{method:'POST',credentials:'same-origin',headers:{'Content-Type':'text/plain','X-Growatt-CSRF':token},body});output.textContent=await r.text();}catch(e){output.textContent='Request result unknown. Check the device before another change.';}}document.querySelectorAll('form').forEach(f=>f.onsubmit=e=>{e.preventDefault();const p=new URLSearchParams(new FormData(f));f.querySelectorAll('[data-secret]').forEach(x=>{if(!x.value&&!document.getElementById('clear_'+x.name).checked)p.delete(x.name);});submit(f.getAttribute('action'),p.toString());});document.querySelector('#close').onclick=()=>submit('/close','');</script></body></html>");
 s.send(200,"text/html",html);
}
bool SecurePortal::body(AdminServer& s,String& value){
 if(s.header("Content-Type")!="text/plain")return false;
#if defined(ESP8266)
 if(s.args()!=0)return false;
#else
 if(s.args()!=1||s.argName(0)!="plain")return false;
#endif
 value=s.arg("plain");if(!value.length()||value.length()>2048)return false;
 const String length=s.header("Content-Length");size_t n=0;if(!length.length())return false;
 for(size_t i=0;i<length.length();++i){const char c=length[i];if(c<'0'||c>'9'||n>(2048u-(c-'0'))/10)return false;n=n*10+c-'0';}
 return n==value.length();
}
void SecurePortal::saveWifi(AdminServer& s){
 String raw,ssid,password;unsigned fields=0;
 const bool valid=body(s,raw)&&parsePortalForm(raw.c_str(),raw.length(),[&](const char* key,size_t size,const char* encoded,size_t n){
  ++fields;if(size==1&&*key=='s')return decodePortalValue(encoded,n,ssid,32);
  if(size==1&&*key=='p')return decodePortalValue(encoded,n,password,64);
  return false;
 });
 if(!valid||fields!=2||!ssid.length()||!validWifiPassword(password.c_str())){s.send(400,"text/plain","Invalid WiFi settings");return;}
 s.send(200,"text/plain","WiFi settings accepted. Reconnect after restart.");s.client().stop();
 WiFi.persistent(true);WiFi.begin(ssid.c_str(),password.c_str());WiFi.persistent(false);manager_->stopConfigPortal();
}
void SecurePortal::saveParams(AdminServer& s){
 String raw;std::vector<std::pair<WiFiManagerParameter*,String>> changes;
 const bool valid=body(s,raw)&&parsePortalForm(raw.c_str(),raw.length(),[&](const char* key,size_t size,const char* encoded,size_t n){
  for(int i=0;i<manager_->getParametersCount();++i){auto* p=manager_->getParameters()[i];const char* id=p->getID();
   if(id&&std::strlen(id)==size&&!std::memcmp(id,key,size)){
    const int maximum=p->getValueLength();String value;
    if(maximum<0||maximum>256||!decodePortalValue(encoded,n,value,static_cast<size_t>(maximum)))return false;
    changes.emplace_back(p,value);return true;
   }
  }
  return false;
 });
 if(!valid||changes.empty()){s.send(400,"text/plain","Invalid parameters");return;}
 for(auto& change:changes)change.first->setValue(change.second.c_str(),change.first->getValueLength());
 s.send(200,"text/plain","Parameters saved");s.client().stop();if(saveParams_)saveParams_();
}
void SecurePortal::handle(AdminServer& s){
 const char* method=s.method()==HTTP_GET?"GET":s.method()==HTTP_POST?"POST":"OTHER";
 const auto route=portalRoute(method,s.uri().c_str(),static_cast<bool>(bench_));
 if(route==PortalRoute::Denied){s.send(404,"text/plain","Not found");return;}
 if(route==PortalRoute::WrongMethod){s.send(405,"text/plain","Method not allowed");return;}
 if(route==PortalRoute::Token){access_->sendToken(s,true);return;}
 const bool mutate=route==PortalRoute::SaveWifi||route==PortalRoute::SaveParams||route==PortalRoute::Close;
 if(!access_->require(s,mutate?AdminUse::Mutate:AdminUse::View,true))return;
 if(route==PortalRoute::SaveWifi){saveWifi(s);return;}
 if(route==PortalRoute::SaveParams){saveParams(s);return;}
 if(route==PortalRoute::Close){s.send(200,"text/plain","Portal closed");s.client().stop();manager_->stopConfigPortal();return;}
 if(route==PortalRoute::Bench){bench_(s);return;}
 if(route==PortalRoute::Params){
  String fields=F("<form method=\"post\" action=\"/paramsave\">");
  for(int i=0;i<manager_->getParametersCount();++i){auto* p=manager_->getParameters()[i];if(!p->getID())continue;
   const String id=escaped(p->getID());String lowered=p->getID();lowered.toLowerCase();const bool secret=lowered.indexOf("pass")>=0||lowered.indexOf("pwd")>=0||lowered.indexOf("secret")>=0;
   fields+=F("<p><label>");fields+=escaped(p->getLabel()?p->getLabel():p->getID());fields+=F(" <input name=\"");fields+=id;
   if(secret){fields+=F("\" type=\"password\" data-secret></label><label><input type=\"checkbox\" id=\"clear_");fields+=id;fields+=F("\">Clear saved password</label></p>");}
   else{fields+=F("\" value=\"");fields+=escaped(p->getValue());fields+=F("\"></label></p>");}
  }
  fields+=F("<button>Save parameters</button></form>");page(s,fields);return;
 }
 page(s,F("<form method=\"post\" action=\"/wifisave\"><label>SSID <input name=\"s\" required maxlength=\"32\"></label><label>Password <input name=\"p\" type=\"password\" maxlength=\"64\"></label><button>Save WiFi</button></form>"));
}
