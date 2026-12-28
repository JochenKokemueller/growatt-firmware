#pragma once
#include "AdminAccess.h"
#include "AdminUploadState.h"
#if defined(ESP8266)
using AdminHandler=esp8266webserver::RequestHandler<WiFiServer>;
#else
using AdminHandler=RequestHandler;
#endif
class AdminUpload {
 AdminServer* server_=nullptr;AdminAccess* access_=nullptr;
 AdminUploadState state_;bool begun_=false,responseSent_=false,ingressChecked_=false,ingressAllowed_=false;
public:
 void install(AdminServer& server,AdminAccess& access);
 void beginRequest();
 bool authorizeIngress();
 void receive(HTTPUpload& upload);
 void finish();
 void poll();
 void abortPending();
};
