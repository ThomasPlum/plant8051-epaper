#include "frame_parser.h"
#include <string.h>
namespace plant {
void FrameParser::expire(uint32_t now) {
  if (used_ && static_cast<uint32_t>(now - startedAt_) > 250u) {
    ++rejected_; used_ = 0;
  }
}
void FrameParser::discard(size_t n, uint32_t now) {
  used_ -= n;
  memmove(bytes_,bytes_ + n,used_);
  startedAt_ = now;
}
const uint8_t *FrameParser::feedFrame(uint8_t byte, uint32_t now) {
  expire(now);
  if (!used_) startedAt_ = now;
  bytes_[used_++] = byte;
  // Sliding resynchronization also retains a valid frame beginning inside a
  // corrupted/truncated candidate; it never trusts the received length byte.
  for (;;) {
    if (!used_) return nullptr;
    if (bytes_[0] != 0xa5) { discard(1,now); continue; }
    if (used_ < 2) return nullptr;
    if (bytes_[1] != 0x5a) { discard(1,now); continue; }
    if (used_ < 5) return nullptr;
    if (bytes_[2] != PLANT_PROTOCOL_VERSION || (bytes_[3] < PLANT_PACKET_SNAPSHOT || bytes_[3] > PLANT_PACKET_ROW) ||
        bytes_[4] != PLANT_PAYLOAD_SIZE) {
      ++rejected_; discard(1,now); continue;
    }
    if (used_ < PLANT_FRAME_SIZE) return nullptr;
    const bool valid = bytes_[3] == PLANT_PACKET_SNAPSHOT ? protocol_validate(bytes_) != 0 :
      bytes_[3] == PLANT_PACKET_EVENT ? protocol_event_parse(bytes_) != nullptr :
      protocol_page_parse(bytes_) != nullptr;
    if (!valid) {
      ++rejected_; discard(1,now); continue;
    }
    used_ = 0; ++accepted_;
    return bytes_;
  }
}
bool FrameParser::feed(uint8_t byte, uint32_t now, Snapshot &out) {
  const uint8_t *f=feedFrame(byte,now);
  if (!f || f[3]!=PLANT_PACKET_SNAPSHOT) return false;
  out.sequence=protocol_get_u16(f+5);
  memcpy(out.payload,f+7,PLANT_PAYLOAD_SIZE);
  out.receivedAt=now;
  return true;
}
bool LatestSnapshot::accept(const Snapshot &s) {
  // A physical UART is ordered. Every distinct valid snapshot can resync after
  // sender reboot or counter wrap; an exact duplicate does not extend freshness.
  if (hasData_ && s.sequence == latest_.sequence &&
      protocol_get_u32(s.payload + PP_UPTIME_MS) ==
      protocol_get_u32(latest_.payload + PP_UPTIME_MS)) return false;
  latest_ = s; hasData_ = true; return true;
}
} // namespace plant
