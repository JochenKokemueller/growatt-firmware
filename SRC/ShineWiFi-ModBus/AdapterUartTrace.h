#pragma once
#include <cstddef>
#include <cstdint>
namespace AdapterDiagnostics {
template<size_t N> struct ByteCapture {
  uint8_t bytes[N]{};
  uint32_t total=0;
  uint16_t used=0;
  void append(uint8_t value) {
    if(used<N)bytes[used++]=value;
    if(total<UINT32_MAX)++total;
  }
  bool truncated() const { return total>used; }
};
struct UartRecord {
  ByteCapture<16> tx;
  ByteCapture<256> rx;
  ByteCapture<32> drained;
  uint32_t started_ms=0, elapsed_ms=0, baud=0, first_rx_ms=0, last_rx_ms=0;
  uint16_t address=0,count=0;
  uint8_t source=0,function=0,result=0,errors_before=0,errors_after=0;
  bool valid=false,rx_seen=false,errors_available=false;
};
struct UartSnapshot { UartRecord last_read,failed_read; };
class UartTrace {
 public:
  void begin(uint8_t source,uint8_t function,uint16_t address,uint16_t count,
             uint32_t baud,uint32_t now,uint8_t errors,bool errorsAvailable) {
    active_=function==3 || function==4;
    transmitted_=false;
    if(!active_)return;
    current_=UartRecord{};
    current_.source=source;current_.function=function;current_.address=address;
    current_.count=count;current_.baud=baud;current_.started_ms=now;
    current_.errors_before=errors;current_.errors_available=errorsAvailable;
  }
  void write(uint8_t byte,size_t accepted) {
    if(!active_ || !accepted)return;
    transmitted_=true;current_.tx.append(byte);
  }
  void read(int byte,uint32_t now) {
    if(!active_ || byte<0)return;
    if(!transmitted_) {current_.drained.append(static_cast<uint8_t>(byte));return;}
    current_.rx.append(static_cast<uint8_t>(byte));
    const uint32_t elapsed=now-current_.started_ms;
    if(!current_.rx_seen) {current_.first_rx_ms=elapsed;current_.rx_seen=true;}
    current_.last_rx_ms=elapsed;
  }
  void finish(uint8_t result,uint32_t now,uint8_t errors) {
    if(!active_)return;
    current_.valid=true;current_.result=result;current_.elapsed_ms=now-current_.started_ms;
    current_.errors_after=errors;
    snapshot_.last_read=current_;
    if(result)snapshot_.failed_read=current_;
    active_=false;
  }
  void copySnapshot(UartSnapshot& out) const {out=snapshot_;}
 private:
  UartRecord current_;
  UartSnapshot snapshot_;
  bool active_=false,transmitted_=false;
};
static_assert(sizeof(UartTrace)+sizeof(UartSnapshot)<=2560,"UART recorder and HTTP snapshots exceed storage budget");
} // namespace AdapterDiagnostics
