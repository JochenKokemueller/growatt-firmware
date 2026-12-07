#include "AlignedImageRead.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <cstring>
int main(){
 std::vector<uint8_t> bytes(1024);for(size_t i=0;i<bytes.size();++i)bytes[i]=uint8_t(i);
 for(size_t offset=0;offset<8;++offset)for(size_t size:{size_t(1),size_t(3),size_t(8),size_t(255),size_t(257)}){
  std::vector<uint8_t> out(size+1);unsigned calls=0;
  const bool ok=readAlignedImage(0,offset,out.data()+1,size,[&](uint32_t address,uint32_t* b,size_t n){assert(address%4==0&&uintptr_t(b)%4==0&&n%4==0);assert(address+n<=bytes.size());++calls;std::memcpy(b,bytes.data()+address,n);return true;});
  assert(ok&&calls&&std::memcmp(out.data()+1,bytes.data()+offset,size)==0);
 }
 uint8_t out[300];unsigned calls=0;assert(!readAlignedImage(0,1,out,sizeof(out),[&](uint32_t,uint32_t*,size_t){return ++calls<2;}));
 puts("PASS: unaligned image offsets/lengths/buffers use aligned flash reads and propagate failure");
}
