#pragma once
#include <Arduino.h>
#include "AdapterUartTrace.h"
namespace AdapterDiagnostics {
class UartTraceStream final : public Stream {
 public:
  UartTraceStream(Stream& stream,UartTrace& trace):stream_(stream),trace_(trace) {}
  int available() override {return stream_.available();}
  int peek() override {return stream_.peek();}
  int read() override {const int byte=stream_.read();trace_.read(byte,millis());return byte;}
  size_t write(uint8_t byte) override {const size_t accepted=stream_.write(byte);trace_.write(byte,accepted);return accepted;}
  void flush() override {stream_.flush();}
 private:
  Stream& stream_;
  UartTrace& trace_;
};
} // namespace AdapterDiagnostics
