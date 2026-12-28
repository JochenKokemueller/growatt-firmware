#include "AdapterTrace.h"
#include "AdapterDiagnostics.h"
#include <string>
#include <cstdlib>
#include <iostream>
using namespace AdapterDiagnostics;
static void check(bool ok, const char* message) {
  if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
struct MemoryClient {
  std::string bytes;
  size_t write(const uint8_t* data, size_t count) { bytes.append(reinterpret_cast<const char*>(data),count);return count; }
};
int main() {
  for (const char* method : {"POST","HEAD","TRACE","PROPFIND","get"}) for (const char* path : {"/__adapter_diag","/__adapter_uart_diag"}) {
    MemoryClient client;
    check(rejectDiagnosticMethod(method,path,client),"raw non-GET diagnostic request rejected");
    check(client.bytes.find("HTTP/1.1 405 Method Not Allowed\r\n")==0,"rejection transmits HTTP405");
    check(client.bytes.find("Method not allowed")!=std::string::npos,"rejection includes bounded body");
    MemoryClient other;
    check(!rejectDiagnosticMethod(method,"/postQueryModbus",other) && other.bytes.empty(),"other routes unchanged");
  }
  MemoryClient get;
  check(!rejectDiagnosticMethod("GET","/__adapter_diag",get) && get.bytes.empty(),"GET reaches normal handler");
  static_assert(sizeof(TraceBuffer) + sizeof(TraceSnapshot) <= 4096, "Trace storage exceeds budget");
  TraceBuffer buffer;
  TraceSnapshot snapshot{};
  buffer.copySnapshot(snapshot);
  check(snapshot.count == 0 && snapshot.dropped == 0, "empty snapshot");
  for (uint32_t i = 1; i <= 65; ++i) {
    TraceEvent event{}; event.time_ms = i * 10; event.address = 3171; event.result = 0xe2;
    buffer.record(event);
  }
  buffer.copySnapshot(snapshot);
  check(buffer.size() == 64 && snapshot.count == 64 && snapshot.dropped == 1, "overwrite reports loss");
  check(snapshot.events[0].seq == 2 && snapshot.events[63].seq == 65, "oldest-to-newest order");
  check(snapshot.events[0].time_ms == 20 && snapshot.events[63].time_ms == 650, "event data preserved");
  check(snapshot.events[0].address == 3171 && snapshot.events[0].result == 0xe2, "register and result preserved");
  TraceEvent wifi{}; wifi.kind = 3; wifi.aux = -75; buffer.record(wifi);
  check(snapshot.count == 64 && snapshot.dropped == 1 && snapshot.events[63].seq == 65, "snapshot stable during later event");
  TraceSnapshot later{}; buffer.copySnapshot(later);
  check(later.dropped == 2 && later.events[63].aux == -75, "later snapshot includes new event");
  check(elapsedMs(0x10, 0xfffffff0) == 32, "millis rollover duration");
  std::cout << "PASS: empty, overflow, order, stable snapshot and millis rollover; storage "
            << sizeof(TraceBuffer) + sizeof(TraceSnapshot) << " bytes\n";
}
