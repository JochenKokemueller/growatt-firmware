#include "ModbusWriteRequest.h"
#include "Growatt.h"
#include "ReplyStream.h"
#include <ModbusMaster.h>
#include <iostream>
#include <string>
extern ModbusMaster Modbus;

int main() {
  const std::string valid="operation=W&registerType=H&type=16b&function=16&reg=3038&val=40960&val2=5947";
  unsigned cases=0;
  auto reject = [&](const std::string& body,const std::string& type,
                    const std::string& length,bool query=false,size_t visible=std::string::npos) {
    ReplyStream stream({}); Modbus.begin(1,stream); Growatt inverter;
    ModbusWriteRequest request{6,3048,{100,0},1};uint8_t result=0xcc;
    ModbusWriteBody input{body.data(),visible==std::string::npos?body.size():visible,
                         type.data(),type.size(),length.data(),length.size(),query};
    if (executeModbusWriteBody(inverter,input,request,result) || !stream.transmitted.empty() ||
        result!=0xcc || request.address!=3048 || request.values[0]!=100 || request.count!=1) {
      std::cerr << "FAIL: invalid raw write body transmitted or changed outputs\n";return false;
    }
    ++cases;return true;
  };
  for (const auto* key : {"operation","registerType","type","function","reg","val","val2"}) {
    auto body=valid;const auto start=body.find(std::string(key)+"=");const auto end=body.find('&',start);
    body.insert(end==std::string::npos?body.size():end,std::string("\0x",2));
    if (!reject(body,"text/plain",std::to_string(body.size()))) return 1;
    body=valid+"&"+key+"=1";
    if (!reject(body,"text/plain",std::to_string(body.size()))) return 2;
  }
  for (const auto& body : {valid+"&function",valid+"&",valid+"&unknown=1",
       std::string("operation=W&registerType=H&type=16b&reg=3048&val=100&function"),
       valid+"%00x",valid+"=x",std::string(513,'0')})
    if (!reject(body,"text/plain",std::to_string(body.size()))) return 3;
  if (!reject(valid,"text/plain",std::to_string(valid.size()),true) ||
      !reject(valid,"text/plain",std::to_string(valid.size()+1)) ||
      !reject(valid,"text/plain",std::string("72\0x",4)) ||
      !reject(valid,std::string("text/plain\0x",12),std::to_string(valid.size())) ||
      !reject(valid,"application/x-www-form-urlencoded",std::to_string(valid.size())) ||
      !reject(valid+std::string("\0x",2),"text/plain",std::to_string(valid.size()+2),false,valid.size())) return 4;
  std::string padded=valid;
  padded.insert(padded.find("reg=")+4,512-valid.size(),'0');
  for (const auto& accepted : {valid,padded}) {
    ReplyStream stream({1,16,11,222,0,2,0x23,0xd6});Modbus.begin(1,stream);Growatt inverter;
    ModbusWriteRequest request{};uint8_t result=0xcc;const auto length=std::to_string(accepted.size());
    ModbusWriteBody input{accepted.data(),accepted.size(),"text/plain",10,length.data(),length.size(),false};
    if (!executeModbusWriteBody(inverter,input,request,result) || result!=0 ||
        stream.transmitted!=std::vector<uint8_t>{1,16,11,222,0,2,4,0xa0,0,0x17,0x3b,0x60,0x6c}) return 5;
    ++cases;
  }
  std::cout << cases << " raw HTTP body cases passed (full lengths, unique fields, actual UART dispatch).\n";
}
