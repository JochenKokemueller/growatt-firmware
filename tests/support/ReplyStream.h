#pragma once
#include <Arduino.h>
#include <vector>

class ReplyStream final : public Stream {
 public:
  explicit ReplyStream(std::vector<uint8_t> reply) : reply_(reply) {}
  int available() override { return received_.size() - cursor_; }
  int peek() override { return cursor_ < received_.size() ? received_[cursor_] : -1; }
  int read() override {
    return cursor_ < received_.size() ? received_[cursor_++] : -1;
  }
  size_t write(uint8_t value) override {
    transmitted.push_back(value);
    return 1;
  }
  void flush() override { received_ = reply_; }
  std::vector<uint8_t> transmitted;

 private:
  std::vector<uint8_t> reply_;
  std::vector<uint8_t> received_;
  size_t cursor_ = 0;
};
