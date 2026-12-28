#pragma once
#include "AdminPolicy.h"
enum class AdminWriteStatus { GuardDenied, InvalidBody, DeniedRegister, Executed };
struct AdminWriteOutcome { AdminWriteStatus status; ModbusWriteRequest request; uint8_t modbusResult; };
template<class Inverter,class Guard>
AdminWriteOutcome dispatchAdminWrite(Inverter& inverter,const ModbusWriteBody& input,Guard&& authorize,bool chargeOnly){
 AdminWriteOutcome out{AdminWriteStatus::GuardDenied,{},0};
 if(!authorize())return out;
 out.status=AdminWriteStatus::InvalidBody;
 if(!parseModbusWriteBody(input,out.request))return out;
 out.status=AdminWriteStatus::DeniedRegister;
 if(!allowChargeWrite(out.request,chargeOnly))return out;
 out.modbusResult=out.request.function==16?inverter.WriteHoldingRegPair(out.request.address,out.request.values[0],out.request.values[1]):inverter.WriteHoldingReg(out.request.address,out.request.values[0]);
 out.status=AdminWriteStatus::Executed;return out;
}
