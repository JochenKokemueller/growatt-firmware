#include "Esp8266Image.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstdio>
int main(int argc,char** argv){
 assert(argc==2);std::ifstream input(argv[1],std::ios::binary);std::vector<uint8_t> good((std::istreambuf_iterator<char>(input)),{});assert(good.size()>4120);
 auto valid=[](const std::vector<uint8_t>& raw){return validateEsp8266Image(raw.size(),[&](size_t o,uint8_t* b,size_t n){if(o>raw.size()||n>raw.size()-o)return false;std::memcpy(b,raw.data()+o,n);return true;});};
 assert(valid(good));auto b=good;b.pop_back();assert(!valid(b));b=good;b[4120]^=1;assert(!valid(b));b=good;b[4096]=0;assert(!valid(b));b=good;b.resize(4);assert(!valid(b));b=good;b.push_back(0);assert(!valid(b));
 assert(!validateEsp8266Image(good.size(),[](size_t,uint8_t*,size_t){return false;}));
 b=good;for(size_t i=4112;i<4120;++i)b[i]=0;assert(!valid(b));
 puts("PASS: complete ESP8266 image layout/XOR/CRC; truncation, bitflip, appended bytes and read failure rejected");
}
