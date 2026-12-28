#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <algorithm>
inline uint32_t imageWord(const uint8_t* b){return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);}
template<class Read> bool validateEsp8266Image(size_t size,Read read){
 // elf2bin embeds the complete BIN length/CRC in the first IROM segment.
 if(size<4120||size>0x100000||size%16)return false;
 uint8_t metadata[8];if(!read(4112,metadata,8)||imageWord(metadata)!=size)return false;
 const uint32_t expected=imageWord(metadata+4);uint32_t crc=0xffffffffu;
 uint8_t block[256];
 for(size_t offset=0;offset<size;){const size_t n=std::min(sizeof(block),size-offset);if(!read(offset,block,n))return false;
  for(size_t i=0;i<n;++i){const size_t p=offset+i;const uint8_t byte=(p>=4112&&p<4120)?0:block[i];crc^=uint32_t(byte)<<24;for(unsigned bit=0;bit<8;++bit)crc=(crc<<1)^((crc&0x80000000u)?0x04c11db7u:0);}
  offset+=n;
 }
 if(crc!=expected)return false;
 for(size_t base:{size_t(0),size_t(4096)}){
  uint8_t header[8];if(!read(base,header,8)||header[0]!=0xe9||header[1]==0||header[1]>16||header[2]>3)return false;
  const uint32_t entry=imageWord(header+4);if(!((entry>=0x40100000u&&entry<0x40110000u)||(entry>=0x40200000u&&entry<0x40300000u)))return false;
  const size_t limit=base?size:4096;size_t cursor=base+8;uint8_t checksum=0xef;
  for(unsigned segment=0;segment<header[1];++segment){
   uint8_t h[8];if(cursor>limit||limit-cursor<8||!read(cursor,h,8))return false;cursor+=8;
   const uint32_t address=imageWord(h),length=imageWord(h+4);
   if(length>limit-cursor)return false;
   const bool ram=address>=0x3ffe8000u&&address<0x40000000u&&length<=0x40000000u-address;
   const bool iram=address>=0x40100000u&&address<0x40110000u&&length<=0x40110000u-address;
   const bool irom=address>=0x40200000u&&address<0x40300000u&&length<=0x40300000u-address;
   if(length&&!ram&&!iram&&!irom)return false;
   for(size_t used=0;used<length;){const size_t n=std::min(sizeof(block),size_t(length)-used);if(!read(cursor+used,block,n))return false;
    for(size_t i=0;i<n;++i){const size_t p=cursor+used+i;checksum^=(p>=4112&&p<4120)?0:block[i];}used+=n;
   }
   cursor+=length;
  }
  const size_t checksumAt=cursor|size_t(15);uint8_t value;
  if(checksumAt>=limit||!read(checksumAt,&value,1)||value!=checksum)return false;
  if(base&&checksumAt+1!=size)return false;
 }
 return true;
}
