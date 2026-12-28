#include <ESP8266WiFi.h>
#include "AdminAccess.h"
#include "AdapterDiagnostics.h"
#include <cassert>
#include <iostream>
int main() {
  AdminAccess access;AdminServer server;access.begin();access.attach(server);
  AdapterDiagnostics::begin(server,access);
  server.request("GET","/__adapter_uart_diag");
  assert(server.response==200 && server.type=="application/json");
  assert(server.body.find("\"last_read\":null")!=std::string::npos && server.body.find("\"failed_read\":null")!=std::string::npos);
  auto& tap=AdapterDiagnostics::modbusStream(Serial);
  Serial.overrun=true;Serial.rxError=true;
  AdapterDiagnostics::modbusBegin(3,3,3039,1,115200);
  assert(!Serial.overrun && !Serial.rxError);
  tap.write(1);Serial.input={1,3,2,0};
  while(tap.available())tap.read();
  Serial.rxError=true;AdapterDiagnostics::modbusEnd(0xe2);
  assert(!Serial.rxError);
  AdapterDiagnostics::modbusBegin(2,4,0,50,115200);tap.write(1);AdapterDiagnostics::modbusEnd(0);
  size_t calls=Serial.calls;
  server.request("GET","/__adapter_uart_diag");
  assert(Serial.calls==calls && server.response==200);
  assert(server.responseHeaders["Cache-Control"]=="no-store");
  assert(server.body.find("\"hex\":\"01030200\"")!=std::string::npos);
  assert(server.body.find("\"result\":226")!=std::string::npos);
  assert(server.body.find("\"errors_before\":3")!=std::string::npos && server.body.find("\"errors_after\":2")!=std::string::npos);
  std::cout<<server.body<<'\n';
  AdapterDiagnostics::modbusBegin(2,4,1009,55,115200);tap.write(1);
  Serial.input.clear();Serial.cursor=0;for(int i=0;i<500;++i)Serial.input.push_back(i&255);
  while(tap.available())tap.read();
  AdapterDiagnostics::modbusEnd(0xe2);
  calls=Serial.calls;server.request("GET","/__adapter_uart_diag");
  assert(server.response==200 && Serial.calls==calls);
  std::cout<<server.body<<'\n';
  server.authorized=false;server.request("GET","/__adapter_uart_diag");assert(server.response==401 && server.body.empty());
  server.authorized=true;
  for(const char* host:{"foreign.invalid",static_cast<const char*>(nullptr)}) {
    server.request("GET","/__adapter_uart_diag",host);assert(server.response==403 && server.body.find("hex")==std::string::npos);
  }
  server.request("GET","/__adapter_uart_diag","192.0.2.10","http://foreign.invalid");assert(server.response==403);
  for(const char* method:{"POST","HEAD","TRACE","PROPFIND","get"})for(const char* path:{"/__adapter_diag","/__adapter_uart_diag"}) {
    server.request(method,path);assert(server.response==405 && server.body.empty());
  }
  server.request("GET","/__adapter_diag");assert(server.response==200 && server.body.find("\"events\":[")!=std::string::npos);
  assert(Serial.calls==calls);
  std::cout<<"PASS: actual UART HTTP handler auth, Host/Origin, raw methods, frames and zero UART calls\n";
}
