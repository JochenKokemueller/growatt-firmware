#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

// SPI flash requires aligned addresses, destinations and read lengths. Image
// headers and checksums do not; copy their exact byte range through this buffer.
template<class Read>
bool readAlignedImage(uint32_t base, size_t offset, uint8_t* output,
                      size_t length, Read read) {
 const uint32_t maximum=std::numeric_limits<uint32_t>::max();
 if(offset>maximum-base||length>maximum-base-offset)return false;
 uint32_t address=base+offset;
 uint32_t buffer[64];
 while(length){
  const size_t skip=address%4;
  const size_t count=std::min(length,sizeof(buffer)-skip);
  const size_t aligned=(skip+count+3)&~size_t(3);
  if(!read(address-uint32_t(skip),buffer,aligned))return false;
  std::memcpy(output,reinterpret_cast<const uint8_t*>(buffer)+skip,count);
  address+=count;output+=count;length-=count;
 }
 return true;
}
