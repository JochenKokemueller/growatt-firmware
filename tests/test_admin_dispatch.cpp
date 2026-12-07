#include "AdminWrite.h"
#include "ModbusReadReply.h"
#include "Growatt.h"
#include "ReplyStream.h"
#include <ModbusMaster.h>
#include <cassert>
#include <string>
#include <cstdio>
extern ModbusMaster Modbus;
static void check(const std::string& body,bool auth,AdminWriteStatus expected,bool sent){
 ReplyStream stream({1,16,11,222,0,2,0x23,0xd6});Modbus.begin(1,stream);Growatt inverter;
 const auto n=std::to_string(body.size());ModbusWriteBody input{body.data(),body.size(),"text/plain",10,n.data(),n.size(),false};int calls=0;
 const auto out=dispatchAdminWrite(inverter,input,[&](){++calls;return auth;},true);
 assert(calls==1&&out.status==expected);assert(stream.transmitted.empty()!=sent);
 if(sent){assert(out.modbusResult==0);assert(stream.transmitted==std::vector<uint8_t>({1,16,11,222,0,2,4,0xa0,0,0x17,0x3b,0x60,0x6c}));}
}
static void test_nas_read_remains_numeric(){
 ReplyStream stream({1,4,2,0,9,121,54});Modbus.begin(1,stream);Growatt inverter;uint16_t value=0;assert(inverter.ReadInputReg(3171,&value));char out[16];formatModbus16(out,sizeof(out),value);assert(std::string(out)=="9");
 formatModbus16(out,sizeof(out),65535);assert(std::string(out)=="65535");
}
int main(){
 test_nas_read_remains_numeric();
 const std::string pair="operation=W&registerType=H&type=16b&function=16&reg=3038&val=40960&val2=5947";
 check(pair,false,AdminWriteStatus::GuardDenied,false);
 check("invalid",false,AdminWriteStatus::GuardDenied,false);
 check("operation=W&registerType=H&type=16b&reg=3000&val=1",true,AdminWriteStatus::DeniedRegister,false);
 check("operation=W&registerType=H&type=16b&reg=3048&val=101",true,AdminWriteStatus::DeniedRegister,false);
 check("operation=W&registerType=H&type=16b&function=16&reg=3038&val=40960",true,AdminWriteStatus::InvalidBody,false);
 check(pair,true,AdminWriteStatus::Executed,true);
 puts("PASS: unauthorized pair, restricted registers, invalid body and authorized exact UART frame");
}
