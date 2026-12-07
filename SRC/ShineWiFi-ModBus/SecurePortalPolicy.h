#pragma once
#include "AdminPolicy.h"
enum class PortalRoute { Home, Wifi, Params, Token, SaveWifi, SaveParams, Close, Bench, WrongMethod, Denied };
inline PortalRoute portalRoute(const char* method,const char* path,bool bench){
 if(!method||!path)return PortalRoute::Denied;
 const bool get=std::strcmp(method,"GET")==0,post=std::strcmp(method,"POST")==0;
 if(!get&&!post)return PortalRoute::Denied;
 if(!std::strcmp(path,"/")||!std::strcmp(path,"/admin"))return get?PortalRoute::Home:PortalRoute::WrongMethod;
 if(!std::strcmp(path,"/wifi")||!std::strcmp(path,"/0wifi"))return get?PortalRoute::Wifi:PortalRoute::WrongMethod;
 if(!std::strcmp(path,"/param"))return get?PortalRoute::Params:PortalRoute::WrongMethod;
 if(!std::strcmp(path,"/admin/token"))return get?PortalRoute::Token:PortalRoute::WrongMethod;
 if(!std::strcmp(path,"/wifisave"))return post?PortalRoute::SaveWifi:PortalRoute::WrongMethod;
 if(!std::strcmp(path,"/paramsave"))return post?PortalRoute::SaveParams:PortalRoute::WrongMethod;
 if(!std::strcmp(path,"/close"))return post?PortalRoute::Close:PortalRoute::WrongMethod;
 if(bench&&!std::strcmp(path,"/__bench"))return get?PortalRoute::Bench:PortalRoute::WrongMethod;
 return PortalRoute::Denied;
}
inline int portalHex(unsigned char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
template<class Text>
bool decodePortalValue(const char* input,size_t length,Text& output,size_t maximum){
 output="";
 for(size_t i=0;i<length;++i){
  unsigned char c=input[i];
  if(c=='+')c=' ';
  else if(c=='%'){
   if(i+2>=length)return false;
   const int a=portalHex(input[i+1]),b=portalHex(input[i+2]);if(a<0||b<0)return false;
   c=static_cast<unsigned char>((a<<4)|b);i+=2;
  }
  if(c<32||c==127||output.length()>=maximum)return false;
  output+=static_cast<char>(c);
 }
 return true;
}
template<class Visitor>
bool parsePortalForm(const char* body,size_t length,Visitor visitor){
 if(!body||!length||length>2048)return false;
 struct Key {const char* start;size_t length;};Key seen[32];size_t fields=0,start=0;
 for(size_t i=0;i<length;++i)if(static_cast<unsigned char>(body[i])<32||static_cast<unsigned char>(body[i])>126)return false;
 while(start<length){
  size_t end=start;while(end<length&&body[end]!='&')++end;
  size_t equal=start;while(equal<end&&body[equal]!='=')++equal;
  const size_t keyLength=equal-start;
  if(equal==end||!keyLength||keyLength>40||fields==32)return false;
  for(size_t i=start;i<equal;++i)if(!std::isalnum(static_cast<unsigned char>(body[i]))&&body[i]!='_')return false;
  for(size_t i=0;i<fields;++i)if(seen[i].length==keyLength&&!std::memcmp(seen[i].start,body+start,keyLength))return false;
  seen[fields++]={body+start,keyLength};
  if(!visitor(body+start,keyLength,body+equal+1,end-equal-1))return false;
  if(end==length)return true;
  start=end+1;if(start==length)return false;
 }
 return false;
}
inline bool validWifiPassword(const char* value){
 const size_t n=std::strlen(value);if(!n)return true;
 if(n==64){for(size_t i=0;i<n;++i)if(portalHex(value[i])<0)return false;return true;}
 if(n<8||n>63)return false;
 for(size_t i=0;i<n;++i)if(static_cast<unsigned char>(value[i])<32||static_cast<unsigned char>(value[i])>126)return false;
 return true;
}
