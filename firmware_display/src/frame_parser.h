#ifndef PLANT_FRAME_PARSER_H
#define PLANT_FRAME_PARSER_H
#include <stddef.h>
#include <stdint.h>
#include <protocol.h>
namespace plant {
struct Snapshot {
  uint8_t payload[PLANT_PAYLOAD_SIZE] = {};
  uint16_t sequence = 0;
  uint32_t receivedAt = 0;
};
class FrameParser {
 public:
  const uint8_t *feedFrame(uint8_t byte, uint32_t now);
  bool feed(uint8_t byte, uint32_t now, Snapshot &out);
  void expire(uint32_t now);
  void reset() { used_ = 0; }
  uint32_t rejected() const { return rejected_; }
  uint32_t accepted() const { return accepted_; }
 private:
  uint8_t bytes_[PLANT_FRAME_SIZE] = {};
  size_t used_ = 0;
  uint32_t startedAt_ = 0, rejected_ = 0, accepted_ = 0;
  void discard(size_t n, uint32_t now);
};
class LatestSnapshot {
 public:
  bool accept(const Snapshot &snapshot);
  bool hasData() const { return hasData_; }
  const Snapshot &get() const { return latest_; }
  bool stale(uint32_t now) const {
    return !hasData_ || static_cast<uint32_t>(now - latest_.receivedAt) > 5000u;
  }
 private:
  bool hasData_ = false;
  Snapshot latest_;
};
} // namespace plant
#endif
