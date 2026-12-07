#include "ModbusWriteRequest.h"
#include "Growatt.h"
#include "ReplyStream.h"
#include <ModbusMaster.h>
#include <iostream>
#include <string>
extern ModbusMaster Modbus;

// The HTTP write contract now carries one complete, length-aware body.
template<class Inverter>
bool executeFields(Inverter& inverter, const char* fn, const char* adr,
                   const char* first, const char* second,
                   ModbusWriteRequest& request, uint8_t& result) {
  std::string body="operation=W&registerType=H&type=16b";
  if (fn) body+="&function="+std::string(fn);
  if (adr) body+="&reg="+std::string(adr);
  if (first) body+="&val="+std::string(first);
  if (second) body+="&val2="+std::string(second);
  const auto length=std::to_string(body.size());
  ModbusWriteBody input{body.data(),body.size(),"text/plain",10,
                       length.data(),length.size(),false};
  return executeModbusWriteBody(inverter,input,request,result);
}

// Breaks caught: permissive integer conversion, missing second word, range wrap,
// partial mutation on invalid data and parser/dispatch selecting a different frame.
int main() {
  struct Valid {
    const char* function; const char* address; const char* first; const char* second;
    unsigned fn, addr, v0, v1, count;
  };
  const Valid valid[] = {
    {nullptr,"3048","100",nullptr,6,3048,100,0,1},
    {"6","65535","65535",nullptr,6,65535,65535,0,1},
    {"6","0","0",nullptr,6,0,0,0,1},
    {"16","3038","40960","5947",16,3038,40960,5947,2},
    {"16","65534","0","65535",16,65534,0,65535,2},
    {"16","0","0","0",16,0,0,0,2},
    {"16","03038","040960","05947",16,3038,40960,5947,2},
  };
  unsigned cases=0;
  for (const auto& test : valid) {
    ModbusWriteRequest request{};
    if (!parseModbusWriteRequest(test.function,test.address,test.first,test.second,request) ||
        request.function!=test.fn || request.address!=test.addr || request.count!=test.count ||
        request.values[0]!=test.v0 || request.values[1]!=test.v1) {
      std::cerr << "FAIL: valid request rejected or parsed incorrectly\n"; return 1;
    }
    ++cases;
  }
  auto reject = [&](const char* fn,const char* adr,const char* v0,const char* v1) {
    ReplyStream stream({}); Modbus.begin(1,stream); Growatt inverter;
    ModbusWriteRequest request{6,3048,{100,0},1}; uint8_t result=0xcc;
    const bool accepted=executeFields(inverter,fn,adr,v0,v1,request,result);
    if (accepted || !stream.transmitted.empty() || result!=0xcc ||
        request.function!=6 || request.address!=3048 || request.values[0]!=100 ||
        request.values[1]!=0 || request.count!=1) {
      std::cerr << "FAIL: invalid request mutated output or transmitted\n"; return false;
    }
    ++cases; return true;
  };
  for (const auto* fn : {"","016","16x","3","-1"," 16"})
    if (!reject(fn,"3038","40960","5947")) return 2;
  const std::string huge(100,'9');
  const char* invalid[] = {nullptr,"","-1","+1"," 1","1 ","1x","65536",huge.c_str()};
  for (const auto* value : invalid) {
    if (!reject("16",value,"40960","5947") ||
        !reject("16","3038",value,"5947") ||
        !reject("16","3038","40960",value)) return 3;
  }
  if (!reject("16","65535","0","0") ||
      !reject("6","3038","0","") || !reject(nullptr,"3038","0","1")) return 4;
  struct Dispatch {
    const char* function; const char* address; const char* first; const char* second;
    std::vector<uint8_t> reply, frame; uint8_t code;
  };
  const Dispatch dispatch[] = {
    {"16","3038","40960","5947", {1,16,11,222,0,2,0x23,0xd6},
      {1,16,11,222,0,2,4,0xa0,0,0x17,0x3b,0x60,0x6c},0},
    {nullptr,"3048","100",nullptr,{1,6,11,232,0,100,10,49},
      {1,6,11,232,0,100,10,49},0},
    {"6","3048","100",nullptr,{1,0x86,3,2,0x61},
      {1,6,11,232,0,100,10,49},3},
    {"16","3038","40960","5947",{1,0x90,1,0x8d,0xc0},
      {1,16,11,222,0,2,4,0xa0,0,0x17,0x3b,0x60,0x6c},1},
  };
  for (const auto& test : dispatch) {
    ReplyStream stream(test.reply); Modbus.begin(1,stream); Growatt inverter;
    ModbusWriteRequest request{}; uint8_t result=0xcc;
    if (!executeFields(inverter,test.function,test.address,test.first,test.second,request,result) ||
        stream.transmitted!=test.frame || result!=test.code) {
      std::cerr << "FAIL: actual write dispatch changed frame/result\n"; return 5;
    }
    ++cases;
  }
  std::cout << cases << " request cases passed (real parser/dispatch/library, emulated UART).\n";
}
