#include "AdminPolicy.h"
#include <cassert>
#include <cstring>
#include <cstdio>
static void test_policy_requires_auth_before_token() {
 AdminRequest r{"POST","192.0.2.10",nullptr,nullptr,false,false,false};
 assert(adminRequestPolicy(r,AdminUse::Mutate,"192.0.2.10","growatt")==AdminResult::Unauthorized);
 r.authenticated=true; assert(adminRequestPolicy(r,AdminUse::Mutate,"192.0.2.10","growatt")==AdminResult::Allow);
 r.method="GET";assert(adminRequestPolicy(r,AdminUse::Mutate,"192.0.2.10","growatt")==AdminResult::MethodNotAllowed);
}
static void test_host_origin_exact_match() {
 for(const char* host:{"192.0.2.10","192.0.2.10:80","growatt","growatt.local","growatt.lan"}) {
  AdminRequest r{"GET",host,nullptr,nullptr,true,false,false};assert(adminRequestPolicy(r,AdminUse::View,"192.0.2.10","growatt")==AdminResult::Allow);
 }
 for(const char* host:{"evil.test","growatt.lan.evil","192.0.2.10:8080","","growatt@evil","growatt:080"}) {
  AdminRequest r{"GET",host,nullptr,nullptr,true,false,false};assert(adminRequestPolicy(r,AdminUse::View,"192.0.2.10","growatt")==AdminResult::Forbidden);
 }
 for(const char* origin:{"null","http://evil","https://192.0.2.10","http://192.0.2.10.evil","http://growatt.lan"}) {
  AdminRequest r{"POST","192.0.2.10",origin,nullptr,true,false,false};assert(adminRequestPolicy(r,AdminUse::Mutate,"192.0.2.10","growatt")==AdminResult::Forbidden);
 }
 AdminRequest r{"POST","192.0.2.10","http://192.0.2.10",nullptr,true,false,false};assert(adminRequestPolicy(r,AdminUse::Mutate,"192.0.2.10","growatt")==AdminResult::Allow);
}
static void test_portal_requires_local_ap_interface() {
 AdminRequest r{"GET","192.168.4.1",nullptr,nullptr,true,true,false};assert(adminRequestPolicy(r,AdminUse::View,"192.168.4.1","growatt")==AdminResult::Forbidden);
 r.viaAp=true;assert(adminRequestPolicy(r,AdminUse::View,"192.168.4.1","growatt")==AdminResult::Allow);
}
static void test_token_once_expiry_and_wrap() {
 AdminToken t;uint8_t random[16]={1,2,3};char token[33];std::strcpy(token,t.issue(random,0));
 assert(!t.consume("wrong",0));assert(t.consume(token,599999));assert(!t.consume(token,599999));
 std::strcpy(token,t.issue(random,10));assert(!t.consume(token,600010));
 std::strcpy(token,t.issue(random,0xfffffff0));assert(t.consume(token,24));
 std::strcpy(token,t.issue(random,0));t.expire(600000);assert(!t.consume(token,1));
 std::strcpy(token,t.issue(random,0));t.clear();assert(!t.consume(token,1));
 uint8_t second[16]={4};std::strcpy(token,t.issue(random,0));t.issue(second,0);assert(!t.consume(token,1));
}
static void test_restricted_write_values() {
 ModbusWriteRequest r{16,3038,{40960,5947},2};assert(allowChargeWrite(r,true));r.values[0]=0;r.values[1]=0;assert(allowChargeWrite(r,true));r.values[1]=5947;assert(!allowChargeWrite(r,true));
 for(uint16_t adr:{3047,3048})for(uint16_t v:{0,1,100,101}){r={6,adr,{v,0},1};assert(allowChargeWrite(r,true)==(v>=1&&v<=100));}
 r={6,3049,{1,0},1};assert(allowChargeWrite(r,true));r.values[0]=2;assert(!allowChargeWrite(r,true));
 r={6,3038,{0,0},1};assert(!allowChargeWrite(r,true));assert(allowChargeWrite(r,false));
}
static void test_secure_runtime_requires_admin_and_ap(){
 assert(!adminCredentialsEnabled("admin","admin","growsolar"));
 assert(!adminCredentialsEnabled("admin","AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA","growsolar"));
 assert(adminCredentialsEnabled("admin","AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA","BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"));
 assert(!adminCredentialsEnabled("","AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA","BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"));
}
static void test_minimum_soc_exact_ten_only(){
 for(uint16_t value:{0,1,9,10,11,100,65535}){
  ModbusWriteRequest r{6,3067,{value,0},1};
  assert(allowChargeWrite(r,true)==(value==10));
  assert(allowChargeWrite(r,false));
 }
 for(uint16_t address:{3066,3068,3082}){
  ModbusWriteRequest r{6,address,{10,0},1};assert(!allowChargeWrite(r,true));
 }
 ModbusWriteRequest pair{16,3067,{10,10},2};assert(!allowChargeWrite(pair,true));
 ModbusWriteRequest invalidCount{6,3067,{10,10},2};assert(!allowChargeWrite(invalidCount,true));
}
int main(){test_secure_runtime_requires_admin_and_ap();test_policy_requires_auth_before_token();test_host_origin_exact_match();test_portal_requires_local_ap_interface();test_token_once_expiry_and_wrap();test_restricted_write_values();test_minimum_soc_exact_ten_only();puts("PASS: 7 admin policy groups");}
