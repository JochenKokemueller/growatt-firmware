#pragma once
#include "AdminPolicy.h"
#if defined(ESP8266)
#include <ESP8266WebServer.h>
using AdminServer=ESP8266WebServer;
#elif defined(ESP32)
#include <WiFi.h>
#include <WebServer.h>
using AdminServer=WebServer;
#endif
class AdminAccess {
 AdminToken token_;
public:
 void begin(){token_.clear();}
 void tick();
 void attach(AdminServer& server,bool portal=false);
 bool require(AdminServer& server,AdminUse use,bool portal=false);
 void sendToken(AdminServer& server,bool portal=false);
 static void headers(AdminServer& server);
 static bool enabled();
};
