#pragma once
#include <Arduino.h>
#include "BoundedHttp.h"
template<class Client> struct ArduinoHttpIO {
 Client& client;
 int read(){return client.read();}
 bool connected(){return client.connected()||client.available();}
 uint32_t now(){return millis();}
 void pause(){yield();}
};
inline String httpString(const std::string& value){String out;out.concat(value.data(),value.size());return out;}
