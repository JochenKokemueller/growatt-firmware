#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

// Host-only UART and clock surface. ModbusMaster itself is compiled unchanged.
class Stream {
 public:
  virtual ~Stream() = default;
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  virtual size_t write(uint8_t value) = 0;
  virtual void flush() = 0;
};

struct HardwareSerial : Stream {
  std::vector<uint8_t> input;size_t cursor=0,calls=0;
  bool overrun=false,rxError=false;
  void begin(unsigned long) {}
  int available() override {++calls;return input.size()-cursor;}
  int read() override {++calls;return cursor<input.size()?input[cursor++]:-1;}
  int peek() override {++calls;return cursor<input.size()?input[cursor]:-1;}
  size_t write(uint8_t) override {++calls;return 1;}
  void flush() override {++calls;}
  unsigned long baudRate() const {return 115200;}
  bool hasOverrun(){const bool v=overrun;overrun=false;return v;}
  bool hasRxError(){const bool v=rxError;rxError=false;return v;}
};
inline HardwareSerial Serial;

inline unsigned long millis() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now() - start)
      .count();
}
inline void delay(unsigned long ms) {
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}
inline uint16_t word(uint16_t value) { return value; }
inline uint16_t word(uint8_t high, uint8_t low) {
  return (static_cast<uint16_t>(high) << 8) | low;
}
#define lowByte(value) (static_cast<uint8_t>((value) & 0xff))
#define highByte(value) (static_cast<uint8_t>(((value) >> 8) & 0xff))
#define bitRead(value, bit) (((value) >> (bit)) & 1UL)
#define bitWrite(value, bit, state) \
  ((state) ? ((value) |= (1UL << (bit))) : ((value) &= ~(1UL << (bit))))
