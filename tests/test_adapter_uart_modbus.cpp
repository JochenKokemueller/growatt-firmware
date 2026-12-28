#include "AdapterUartStream.h"
#include "ReplyStream.h"
#include <ModbusMaster.h>
#include <cassert>
#include <iostream>
using namespace AdapterDiagnostics;
static std::vector<uint8_t> withCrc(std::vector<uint8_t> bytes) {
  uint16_t crc=0xffff;
  for(uint8_t b:bytes) {crc^=b;for(int i=0;i<8;++i)crc=(crc&1)?(crc>>1)^0xa001:crc>>1;}
  bytes.push_back(crc&255);bytes.push_back(crc>>8);return bytes;
}
static void modbusCases() {
  for(uint8_t function:{3,4}) {
    const uint16_t address=function==3?3039:0,count=function==3?1:50;
    std::vector<uint8_t> good={1,function,static_cast<uint8_t>(count*2)};
    for(int i=0;i<count*2;++i)good.push_back(i);
    good=withCrc(good);
    auto bad=good;bad.back()^=1;
    const std::vector<std::vector<uint8_t>> replies={good,{}, {1,function,static_cast<uint8_t>(count*2),0},bad};
    const uint8_t expected[]={0,0xe2,0xe2,0xe3};
    auto frame=withCrc({1,function,static_cast<uint8_t>(address>>8),static_cast<uint8_t>(address),0,static_cast<uint8_t>(count)});
    for(size_t i=0;i<replies.size();++i) {
      ReplyStream direct(replies[i]),wire(replies[i]);UartTrace trace;UartTraceStream tapped(wire,trace);
      ModbusMaster original,observed;original.begin(1,direct);observed.begin(1,tapped);
      const uint8_t plain=function==3?original.readHoldingRegisters(address,count):original.readInputRegisters(address,count);
      trace.begin(3,function,address,count,115200,millis(),0,false);
      const uint8_t result=function==3?observed.readHoldingRegisters(address,count):observed.readInputRegisters(address,count);
      trace.finish(result,millis(),0);UartSnapshot snap;trace.copySnapshot(snap);
      assert(plain==expected[i] && result==plain);
      assert(direct.transmitted==frame && wire.transmitted==frame);
      assert(snap.last_read.tx.total==frame.size() && snap.last_read.rx.total==replies[i].size());
      for(size_t j=0;j<replies[i].size();++j)assert(snap.last_read.rx.bytes[j]==replies[i][j]);
      assert(snap.failed_read.valid==(result!=0));
      if(result==0xe2)assert(snap.last_read.elapsed_ms>=2000);
    }
  }
}
int main(){modbusCases();std::cout<<"PASS: real Modbus frames, complete/empty/partial/CRC replies with unchanged timeout\n";}
