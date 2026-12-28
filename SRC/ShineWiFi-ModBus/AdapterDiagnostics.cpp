#include "AdapterDiagnostics.h"
#if ADAPTER_DIAGNOSTICS == 1
#include <Arduino.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include "AdapterUartStream.h"
#include <ESP8266WebServer.h>
#include "AdminAccess.h"
#ifndef ADAPTER_BUILD_ID
#error "Diagnostic builds require ADAPTER_BUILD_ID"
#endif
#endif
namespace AdapterDiagnostics {
#if defined(ESP8266)
static UartTrace uartRecorder;
static bool hardwareUart=false;
static uint8_t uartErrors() {
  if(!hardwareUart)return 0;
  const bool overrun=Serial.hasOverrun();
  const bool rxError=Serial.hasRxError();
  return (overrun?1:0)|(rxError?2:0);
}
Stream& modbusStream(Stream& serial) {
  static UartTraceStream tap(serial,uartRecorder);
  hardwareUart=&serial==&Serial;
  return tap;
}
#else
Stream& modbusStream(Stream& serial) {return serial;}
#endif
static TraceBuffer recorder;
static TraceEvent transaction;
static uint32_t previousLoop=0, maximumGap=0, pollStart=0, httpStart=0, responseStart=0;
static bool seenLoop=false;
void copySnapshot(TraceSnapshot& snapshot) { recorder.copySnapshot(snapshot); }
void loopTick() {
  const uint32_t now=millis();
  if (seenLoop) {
    const uint32_t gap=elapsedMs(now,previousLoop);
    if (gap>maximumGap) { maximumGap=gap; TraceEvent e{}; e.time_ms=now; e.kind=LoopGap; e.elapsed_ms=gap; recorder.record(e); }
  }
  previousLoop=now; seenLoop=true;
}
void phase(uint8_t kind, uint8_t source) {
  TraceEvent e{}; e.time_ms=millis(); e.kind=kind; e.source=source;
  if (kind==PollBegin) pollStart=e.time_ms;
  if (kind==PollEnd) e.elapsed_ms=elapsedMs(e.time_ms,pollStart);
  if (kind==HttpBegin) httpStart=e.time_ms;
  if (kind==ResponseBegin) { e.elapsed_ms=elapsedMs(e.time_ms,httpStart); responseStart=e.time_ms; }
  if (kind==ResponseEnd) e.elapsed_ms=elapsedMs(e.time_ms,responseStart);
  recorder.record(e);
}
void modbusBegin(uint8_t source, uint8_t function, uint16_t address, uint16_t count, uint32_t baud) {
  transaction=TraceEvent{}; transaction.time_ms=millis(); transaction.kind=ModbusBegin;
  transaction.source=source; transaction.function=function; transaction.address=address;
  transaction.count=count; transaction.aux=static_cast<int32_t>(baud); recorder.record(transaction);
#if defined(ESP8266)
  if(function==3 || function==4)
    uartRecorder.begin(source,function,address,count,baud,transaction.time_ms,uartErrors(),hardwareUart);
#endif
}
void modbusEnd(uint8_t result) {
  TraceEvent e=transaction; e.kind=ModbusEnd; e.result=result;
  e.time_ms=millis(); e.elapsed_ms=elapsedMs(e.time_ms,transaction.time_ms); recorder.record(e);
#if defined(ESP8266)
  if(e.function==3 || e.function==4)uartRecorder.finish(result,e.time_ms,uartErrors());
#endif
}
#if defined(ESP8266)
static WiFiEventHandler connected, disconnected, gotIP;
static TraceSnapshot output;
static void wifiEvent(uint8_t kind, uint8_t reason=0) {
  TraceEvent e{}; e.kind=kind; e.time_ms=millis(); e.result=reason; e.aux=WiFi.RSSI(); recorder.record(e);
}
static UartSnapshot uartOutput;
template<size_t N>
static void sendBytes(ESP8266WebServer& server,const ByteCapture<N>& bytes) {
  char chunk[96];
  snprintf(chunk,sizeof(chunk),"{\"total\":%lu,\"used\":%u,\"truncated\":%s,\"count_saturated\":%s,\"hex\":\"",
    (unsigned long)bytes.total,bytes.used,bytes.truncated()?"true":"false",bytes.total==UINT32_MAX?"true":"false");
  server.sendContent(chunk);
  static constexpr char hex[]="0123456789abcdef";
  for(size_t offset=0;offset<bytes.used;) {
    size_t n=0;
    while(offset<bytes.used && n<64) {const uint8_t byte=bytes.bytes[offset++];chunk[n++]=hex[byte>>4];chunk[n++]=hex[byte&15];}
    chunk[n]='\0';server.sendContent(chunk);
  }
  server.sendContent("\"}");
}
static void sendUartRecord(ESP8266WebServer& server,const UartRecord& record) {
  if(!record.valid){server.sendContent("null");return;}
  char chunk[384],first[12]="null",last[12]="null";
  if(record.rx_seen) {
    snprintf(first,sizeof(first),"%lu",(unsigned long)record.first_rx_ms);
    snprintf(last,sizeof(last),"%lu",(unsigned long)record.last_rx_ms);
  }
  snprintf(chunk,sizeof(chunk),"{\"source\":%u,\"function\":%u,\"address\":%u,\"count\":%u,\"baud\":%lu,\"started_ms\":%lu,\"elapsed_ms\":%lu,\"result\":%u,\"errors_available\":%s,\"errors_before\":%u,\"errors_after\":%u,\"first_rx_ms\":%s,\"last_rx_ms\":%s,\"tx\":",
    record.source,record.function,record.address,record.count,(unsigned long)record.baud,
    (unsigned long)record.started_ms,(unsigned long)record.elapsed_ms,record.result,
    record.errors_available?"true":"false",record.errors_before,record.errors_after,first,last);
  server.sendContent(chunk);sendBytes(server,record.tx);
  server.sendContent(",\"rx\":");sendBytes(server,record.rx);
  server.sendContent(",\"drained\":");sendBytes(server,record.drained);server.sendContent("}");
}
void begin(ESP8266WebServer& server, AdminAccess& access) {
  TraceEvent boot{}; boot.kind=Boot; boot.time_ms=millis(); boot.aux=ESP.getResetInfoPtr()->reason; recorder.record(boot);
  connected=WiFi.onStationModeConnected([](const WiFiEventStationModeConnected&) { wifiEvent(WifiConnected); });
  disconnected=WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected& event) { wifiEvent(WifiDisconnected,event.reason); });
  gotIP=WiFi.onStationModeGotIP([](const WiFiEventStationModeGotIP&) { wifiEvent(WifiGotIP); });
  server.addHook([](const String& method, const String& path, WiFiClient* client, ESP8266WebServer::ContentTypeFunction) {
    return rejectDiagnosticMethod(method.c_str(),path.c_str(),*client)
      ? ESP8266WebServer::CLIENT_MUST_STOP : ESP8266WebServer::CLIENT_REQUEST_CAN_CONTINUE;
  });
  server.on("/__adapter_uart_diag",HTTP_ANY,[&server,&access]() {
    if(server.method()!=HTTP_GET){server.send(405,"text/plain","Method not allowed");return;}
    if(!access.require(server,AdminUse::View))return;
    uartRecorder.copySnapshot(uartOutput);
    char chunk[256];const String mac=WiFi.macAddress();
    snprintf(chunk,sizeof(chunk),"{\"schema\":1,\"build_id\":\"%s\",\"mac\":\"%s\",\"uptime_ms\":%lu,\"capacity\":{\"tx\":16,\"rx\":256,\"drained\":32},\"last_read\":",
      ADAPTER_BUILD_ID,mac.c_str(),(unsigned long)millis());
    server.sendHeader("Cache-Control","no-store");server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200,"application/json","");server.sendContent(chunk);
    sendUartRecord(server,uartOutput.last_read);server.sendContent(",\"failed_read\":");
    sendUartRecord(server,uartOutput.failed_read);server.sendContent("}");server.sendContent("");
  });
  server.on("/__adapter_diag",HTTP_ANY,[&server, &access]() {
    if (server.method()!=HTTP_GET) { server.send(405,"text/plain","Method not allowed"); return; }
    if (!access.require(server, AdminUse::View)) return;
    copySnapshot(output);
    char chunk[512];
    const String mac=WiFi.macAddress();
    const uint32_t heap=ESP.getFreeHeap(), block=ESP.getMaxFreeBlockSize();
    snprintf(chunk,sizeof(chunk),"{\"schema\":1,\"build_id\":\"%s\",\"mac\":\"%s\",\"reset_reason\":%u,\"uptime_ms\":%lu,\"wifi_status\":%u,\"rssi\":%ld,\"free_heap\":%lu,\"max_block\":%lu,\"max_loop_gap_ms\":%lu,\"capacity\":64,\"dropped\":%lu,\"events\":[",
      ADAPTER_BUILD_ID,mac.c_str(),ESP.getResetInfoPtr()->reason,(unsigned long)millis(),(unsigned)WiFi.status(),(long)WiFi.RSSI(),(unsigned long)heap,(unsigned long)block,(unsigned long)maximumGap,(unsigned long)output.dropped);
    server.sendHeader("Cache-Control","no-store"); server.setContentLength(CONTENT_LENGTH_UNKNOWN); server.send(200,"application/json","");
    server.sendContent(chunk);
    for (uint16_t i=0;i<output.count;++i) {
      const TraceEvent& e=output.events[i];
      snprintf(chunk,sizeof(chunk),"%s[%lu,%lu,%u,%u,%u,%u,%u,%u,%lu,%ld]",i?",":"",(unsigned long)e.seq,(unsigned long)e.time_ms,e.kind,e.source,e.function,e.address,e.count,e.result,(unsigned long)e.elapsed_ms,(long)e.aux);
      server.sendContent(chunk);
    }
    server.sendContent("]}"); server.sendContent("");
  });
}
#endif
}  // namespace AdapterDiagnostics
#endif

#if ADAPTER_DIAGNOSTICS != 1
namespace AdapterDiagnostics { Stream& modbusStream(Stream& serial) {return serial;} }
#endif
