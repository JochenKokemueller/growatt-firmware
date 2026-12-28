#include "AdminUpload.h"
#if defined(ESP8266)
#include "VerifiedUpdater.h"
#define Update VerifiedUpdate
#else
#include <Update.h>
#include <esp_ota_ops.h>
#endif
static const char UPLOAD_PAGE[] PROGMEM=R"HTML(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Firmware update</title></head><body><h1>Firmware update</h1><p>Select the verified firmware image. Submit once and wait for confirmation.</p><form><input type="file" required><button>Upload firmware</button></form><pre id="result"></pre><a href="/admin">Administration</a><script>
document.querySelector('form').onsubmit=async e=>{e.preventDefault();const button=e.target.querySelector('button');button.disabled=true;const output=document.querySelector('#result');try{const tr=await fetch('/admin/token',{cache:'no-store',credentials:'same-origin'});if(!tr.ok)throw Error();const token=(await tr.json()).token;const form=new FormData();form.append('firmware',e.target.querySelector('input').files[0],'firmware.bin');const r=await fetch('/firmware',{method:'POST',credentials:'same-origin',headers:{'X-Growatt-CSRF':token},body:form});output.textContent=await r.text();}catch(e){output.textContent='Upload result unknown. Check the running device before another upload.';}finally{button.disabled=false;}};
</script></body></html>)HTML";
class UploadHandler final:public AdminHandler {
 AdminUpload& owner_;
 bool match(const String& uri){if(uri!="/firmware")return false;owner_.beginRequest();return true;}
public:
 explicit UploadHandler(AdminUpload& owner):owner_(owner){}
#if defined(ESP8266)
 bool canHandle(HTTPMethod,const String& uri)override{return match(uri);}
 bool canUpload(const String& uri)override{return uri=="/firmware"&&owner_.authorizeIngress();}
#else
 bool canHandle(AdminServer&,HTTPMethod,const String& uri)override{return match(uri);}
 bool canUpload(AdminServer&,const String& uri)override{return uri=="/firmware"&&owner_.authorizeIngress();}
#endif
 bool handle(AdminServer&,HTTPMethod,const String&)override{owner_.finish();return true;}
 void upload(AdminServer&,const String&,HTTPUpload& data)override{owner_.receive(data);}
};
void AdminUpload::install(AdminServer& server,AdminAccess& access){server_=&server;access_=&access;server.addHandler(new UploadHandler(*this));}
void AdminUpload::abortPending(){
 if(begun_){
  Update.abort();
 }
 begun_=false;state_.fail();
}
void AdminUpload::beginRequest(){abortPending();state_.reset();responseSent_=false;ingressChecked_=false;ingressAllowed_=false;}
bool AdminUpload::authorizeIngress(){
 if(!ingressChecked_){ingressChecked_=true;ingressAllowed_=access_->require(*server_,AdminUse::Mutate);responseSent_=!ingressAllowed_;}
 return ingressAllowed_;
}
void AdminUpload::poll(){if(begun_&&!server_->client().connected())abortPending();}
void AdminUpload::receive(HTTPUpload& u){
 auto& s=*server_;
 if(u.status==UPLOAD_FILE_START){
  if(!ingressChecked_||!ingressAllowed_){abortPending();return;}
  size_t capacity=0;
#if defined(ESP8266)
  const size_t free=ESP.getFreeSketchSpace();if(free>0x1000)capacity=(free-0x1000)&~size_t(0xfff);
#else
  const auto* partition=esp_ota_get_next_update_partition(nullptr);if(partition)capacity=partition->size;
#endif
  const bool validType=s.header("Content-Type").startsWith("multipart/form-data;");
  if(!state_.start(validType&&u.name.length()==8,u.name.c_str(),capacity)){abortPending();return;}
  begun_=Update.begin(capacity,U_FLASH);if(!begun_)state_.fail();
 }else if(u.status==UPLOAD_FILE_WRITE){
  if(!begun_||!state_.accept(u.currentSize)||Update.write(u.buf,u.currentSize)!=u.currentSize)abortPending();
 }else if(u.status==UPLOAD_FILE_END){
  if(!begun_||!state_.fileEnd(u.totalSize))abortPending();
 }else if(u.status==UPLOAD_FILE_ABORTED){abortPending();}
}
void AdminUpload::finish(){
 auto& s=*server_;
 if(s.method()==HTTP_GET){if(access_->require(s,AdminUse::View))s.send_P(200,"text/html",UPLOAD_PAGE);return;}
 if(s.method()!=HTTP_POST){s.send(405,"text/plain","Method not allowed");return;}
 if(responseSent_)return;
 if(!begun_){if(!access_->require(s,AdminUse::Mutate))return;s.send(400,"text/plain","Invalid firmware request");return;}
 const bool ok=finishAdminUpload(state_,Update,s.args()==0&&!Update.hasError());
 if(!ok){abortPending();s.send(400,"text/plain","Firmware update rejected");return;}
 begun_=false;AdminAccess::headers(s);s.send(200,"text/plain","Update Success! Rebooting...");delay(100);s.client().stop();ESP.restart();
}
