#include "AdapterUartStream.h"
#include <cassert>
#include <iostream>
#include <vector>

using namespace AdapterDiagnostics;
struct Wire : Stream {
  std::vector<int> input; size_t cursor=0; std::vector<uint8_t> sent;
  std::vector<int> calls; bool accept=true;
  int available() override { calls.push_back(1);return input.size()-cursor; }
  int peek() override { calls.push_back(2);return cursor<input.size()?input[cursor]:-1; }
  int read() override { calls.push_back(3);return cursor<input.size()?input[cursor++]:-1; }
  size_t write(uint8_t b) override { calls.push_back(4);if(!accept)return 0;sent.push_back(b);return 1; }
  void flush() override { calls.push_back(5); }
};
int main() {
  UartTrace trace; UartSnapshot snap{};trace.copySnapshot(snap);
  assert(!snap.last_read.valid && !snap.failed_read.valid);
  Wire wire;UartTraceStream stream(wire,trace);
  trace.begin(3,3,3039,1,115200,0xfffffff0,3,true);
  wire.input={0xaa};assert(stream.available()==1 && stream.peek()==0xaa);
  assert(stream.read()==0xaa && stream.read()==-1);
  wire.accept=false;assert(stream.write(1)==0);
  wire.accept=true;assert(stream.write(1)==1);stream.flush();
  wire.input.push_back(2);assert(stream.read()==2);
  trace.finish(0xe2,0x10,2);
  trace.copySnapshot(snap);const auto& r=snap.last_read;
  assert(r.valid && r.result==0xe2 && r.elapsed_ms==32);
  assert(r.tx.total==1 && r.tx.bytes[0]==1 && r.drained.total==1 && r.drained.bytes[0]==0xaa);
  assert(r.rx.total==1 && r.rx.bytes[0]==2 && r.rx_seen);
  assert(r.errors_before==3 && r.errors_after==2 && r.errors_available);
  assert(wire.calls==std::vector<int>({1,2,3,3,4,4,5,3}));
  assert(wire.sent==std::vector<uint8_t>({1}));
  trace.begin(2,4,0,50,115200,20,0,true);trace.write(1,1);trace.finish(0,30,0);
  trace.copySnapshot(snap);assert(snap.last_read.result==0 && snap.failed_read.address==3039);
  assert(!snap.last_read.rx_seen);
  for(uint8_t fn:{6,16}) {trace.begin(4,fn,3048,1,115200,40,0,true);trace.write(99,1);trace.read(99,41);trace.finish(0xe2,50,0);}
  trace.copySnapshot(snap);assert(snap.last_read.function==4 && snap.failed_read.function==3);
  trace.begin(2,4,1009,55,115200,60,0,true);
  for(int i=0;i<40;++i)trace.read(i,60);
  for(int i=0;i<25;++i)trace.write(i,1);
  for(int i=0;i<300;++i)trace.read(i&255,61+i);
  trace.finish(0xe3,400,1);trace.copySnapshot(snap);
  assert(snap.failed_read.address==1009 && snap.failed_read.rx.total==300);
  assert(snap.last_read.rx.used==256 && snap.last_read.rx.truncated());
  assert(snap.last_read.tx.used==16 && snap.last_read.tx.total==25 && snap.last_read.tx.truncated());
  assert(snap.last_read.drained.used==32 && snap.last_read.drained.total==40);
  assert(snap.last_read.rx.bytes[0]==0 && snap.last_read.rx.bytes[255]==255);
  assert(snap.last_read.first_rx_ms==1 && snap.last_read.last_rx_ms==300);
  ByteCapture<2> count;count.total=UINT32_MAX-1;count.append(7);count.append(8);count.append(9);
  assert(count.total==UINT32_MAX && count.used==2 && count.bytes[0]==7 && count.bytes[1]==8 && count.truncated());
  std::cout<<"PASS: real Modbus frames/results and UART forwarding, drain, bounds, saturation, rollover and failure retention\n";
}
