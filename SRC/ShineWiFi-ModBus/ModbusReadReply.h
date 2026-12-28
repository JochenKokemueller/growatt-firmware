#pragma once
#include <cstdint>
#include <cstdio>
inline int formatModbus16(char* output,size_t capacity,uint16_t value){
 return std::snprintf(output,capacity,"%u",static_cast<unsigned>(value));
}
