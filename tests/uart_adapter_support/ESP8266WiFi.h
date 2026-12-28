#pragma once
#include "ESP8266WebServer.h"
using WiFiEventHandler=int;
struct WiFiEventStationModeConnected {};
struct WiFiEventStationModeDisconnected {uint8_t reason=0;};
struct WiFiEventStationModeGotIP {};
struct HostWiFi {
 HostIP localIP()const{return {};};HostIP softAPIP()const{return {};}
 template<class F> int onStationModeConnected(F){return 1;}
 template<class F> int onStationModeDisconnected(F){return 1;}
 template<class F> int onStationModeGotIP(F){return 1;}
 int RSSI()const{return -60;}int status()const{return 3;}
 String macAddress()const{return "02:00:00:00:00:01";}
};
inline HostWiFi WiFi;
struct HostESP {
 struct Reset {uint8_t reason=0;} reset;
 Reset* getResetInfoPtr(){return &reset;}
 uint32_t getFreeHeap()const{return 16000;}uint32_t getMaxFreeBlockSize()const{return 12000;}
};
inline HostESP ESP;
