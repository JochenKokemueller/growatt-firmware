#pragma once
#include "ModbusWriteRequest.h"
#include <cstdint>
#include <cstring>
#include <cctype>
enum class AdminResult { Allow, Unauthorized, Forbidden, MethodNotAllowed, Disabled };
enum class AdminUse { View, Token, Mutate };
struct AdminRequest { const char* method; const char* host; const char* origin; const char* token; bool authenticated; bool portal; bool viaAp; };
inline bool adminCredentialsEnabled(const char* user,const char* password,const char* apPassword){
 if(!user||!password||!apPassword||!std::strlen(user)||std::strlen(user)>32||std::strlen(password)<32||std::strlen(apPassword)<32||std::strlen(apPassword)>63)return false;
 for(const char* p=user;*p;++p)if(!std::isalnum(static_cast<unsigned char>(*p))&&*p!='_'&&*p!='-'&&*p!='.')return false;
 return true;
}
class AdminToken {
 char value_[33]{}; uint32_t issued_=0; bool valid_=false;
public:
 const char* issue(const uint8_t bytes[16],uint32_t now) {
  static const char hex[]="0123456789abcdef";
  for(unsigned i=0;i<16;++i){value_[2*i]=hex[bytes[i]>>4];value_[2*i+1]=hex[bytes[i]&15];}
  value_[32]=0;issued_=now;valid_=true;return value_;
 }
 void clear(){valid_=false;std::memset(value_,0,sizeof(value_));}
 void expire(uint32_t now){if(valid_&&static_cast<uint32_t>(now-issued_)>=600000u)clear();}
 bool consume(const char* value,uint32_t now){
  expire(now);if(!valid_||!value||std::strlen(value)!=32)return false;
  uint8_t diff=0;for(unsigned i=0;i<32;++i)diff|=value_[i]^value[i];
  if(diff)return false;
  clear();return true;
 }
};
inline bool adminNormalizedHost(const char* text,char out[100]) {
 if(!text)return false;
 size_t n=std::strlen(text);if(!n||n>=100)return false;
 for(size_t i=0;i<n;++i){unsigned char c=text[i];if(c>127)return false;out[i]=static_cast<char>(std::tolower(c));}out[n]=0;
 char* colon=std::strchr(out,':');if(colon){if(std::strcmp(colon,":80"))return false;*colon=0;}
 return *out!=0;
}
inline bool adminHostAllowed(const char* host,const char* ip,const char* hostname) {
 char h[100],address[100],name[100];if(!adminNormalizedHost(host,h)||!adminNormalizedHost(ip,address)||!adminNormalizedHost(hostname,name))return false;
 if(!std::strcmp(h,address)||!std::strcmp(h,name))return true;
 const size_t n=std::strlen(name);return std::strlen(h)>n&&!std::strncmp(h,name,n)&&(!std::strcmp(h+n,".local")||!std::strcmp(h+n,".lan"));
}
inline AdminResult adminRequestPolicy(const AdminRequest& r,AdminUse use,const char* ip,const char* hostname) {
 if(r.portal&&!r.viaAp)return AdminResult::Forbidden;
 if(!r.authenticated)return AdminResult::Unauthorized;
 if(!r.method||std::strcmp(r.method,use==AdminUse::Mutate?"POST":"GET"))return AdminResult::MethodNotAllowed;
 if(!adminHostAllowed(r.host,ip,hostname))return AdminResult::Forbidden;
 if(r.origin){char host[100],origin[100];if(std::strncmp(r.origin,"http://",7)||!adminNormalizedHost(r.origin+7,origin)||!adminNormalizedHost(r.host,host)||std::strcmp(host,origin))return AdminResult::Forbidden;}
 return AdminResult::Allow;
}
inline bool allowChargeWrite(const ModbusWriteRequest& r,bool restricted) {
 if(!restricted)return true;
 if(r.function==16&&r.count==2&&r.address==3038)return (r.values[0]==40960&&r.values[1]==5947)||(r.values[0]==0&&r.values[1]==0);
 if(r.function!=6||r.count!=1)return false;
 if(r.address==3067)return r.values[0]==10;
 if(r.address==3047||r.address==3048)return r.values[0]>=1&&r.values[0]<=100;
 return r.address==3049&&r.values[0]<=1;
}
