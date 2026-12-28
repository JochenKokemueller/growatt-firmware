#pragma once
#include <cstddef>
#include <cstdint>

namespace AdapterDiagnostics {
constexpr size_t TraceCapacity = 64;
struct TraceEvent {
  uint32_t seq = 0;
  uint32_t time_ms = 0;
  uint32_t elapsed_ms = 0;
  int32_t aux = 0;
  uint16_t address = 0;
  uint16_t count = 0;
  uint8_t kind = 0;
  uint8_t source = 0;
  uint8_t function = 0;
  uint8_t result = 0;
};
struct TraceSnapshot {
  TraceEvent events[TraceCapacity]{};
  uint32_t dropped = 0;
  uint16_t count = 0;
};
inline uint32_t elapsedMs(uint32_t now, uint32_t start) { return now - start; }
class TraceBuffer {
 public:
  void record(TraceEvent event) {
    event.seq = ++sequence_;
    events_[next_] = event;
    next_ = (next_ + 1) % TraceCapacity;
    if (count_ < TraceCapacity) ++count_;
    else ++dropped_;
  }
  void copySnapshot(TraceSnapshot& out) const {
    out.count = count_;
    out.dropped = dropped_;
    const size_t first = count_ == TraceCapacity ? next_ : 0;
    for (size_t i = 0; i < count_; ++i)
      out.events[i] = events_[(first + i) % TraceCapacity];
  }
  size_t size() const { return count_; }
 private:
  TraceEvent events_[TraceCapacity]{};
  uint32_t sequence_ = 0;
  uint32_t dropped_ = 0;
  uint16_t count_ = 0;
  uint16_t next_ = 0;
};
static_assert(sizeof(TraceBuffer) + sizeof(TraceSnapshot) <= 4096,
              "Trace recorder and snapshot exceed storage budget");
}  // namespace AdapterDiagnostics
