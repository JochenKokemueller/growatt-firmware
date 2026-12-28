#pragma once
#include "AdapterTrace.h"
#include <cstring>
#if defined(ESP8266) && ADAPTER_DIAGNOSTICS == 1
#include <ESP8266WebServer.h>
#endif
class AdminAccess;
class Stream;
namespace AdapterDiagnostics {
// Inspect the raw token before the framework normalizes unknown methods to GET.
template<class Client>
inline bool rejectDiagnosticMethod(const char* method, const char* path, Client& client) {
  if ((std::strcmp(path,"/__adapter_diag")!=0 && std::strcmp(path,"/__adapter_uart_diag")!=0) || std::strcmp(method,"GET")==0) return false;
  static constexpr char response[] = "HTTP/1.1 405 Method Not Allowed\r\nConnection: close\r\nContent-Type: text/plain\r\nContent-Length: 18\r\n\r\nMethod not allowed";
  client.write(reinterpret_cast<const uint8_t*>(response),sizeof(response)-1);
  return true;
}
Stream& modbusStream(Stream& serial);
enum Kind : uint8_t { Boot=1, WifiConnected=2, WifiDisconnected=3, WifiGotIP=4,
  LoopGap=5, PollBegin=6, PollEnd=7, HttpBegin=8, ResponseBegin=9, ResponseEnd=10,
  ModbusBegin=11, ModbusEnd=12 };
enum Source : uint8_t { Detection=1, Background=2, DirectRead=3, DirectWrite=4, Http=5 };
#if ADAPTER_DIAGNOSTICS == 1
void loopTick();
void phase(uint8_t kind, uint8_t source);
void modbusBegin(uint8_t source, uint8_t function, uint16_t address, uint16_t count, uint32_t baud);
void modbusEnd(uint8_t result);
void copySnapshot(TraceSnapshot& snapshot);
#if defined(ESP8266)
void begin(ESP8266WebServer& server, AdminAccess& access);
#endif
#else
template<class Server> inline void begin(Server&, AdminAccess&) {}
inline void loopTick() {}
inline void phase(uint8_t, uint8_t) {}
inline void modbusBegin(uint8_t, uint8_t, uint16_t, uint16_t, uint32_t) {}
inline void modbusEnd(uint8_t) {}
inline void copySnapshot(TraceSnapshot& snapshot) { snapshot.count=0; snapshot.dropped=0; }
#endif
}  // namespace AdapterDiagnostics
