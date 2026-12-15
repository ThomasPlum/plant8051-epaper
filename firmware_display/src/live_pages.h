#pragma once
#include "frame_parser.h"
#include "pages.h"

namespace plant {
// The RX task owns assembly. Only this small, complete publication crosses tasks.
struct LiveView {
  PageModel model{};
  uint32_t lastValid=0, pendingSince=0;
  PageModel at(uint32_t now) const;
};
uint32_t liveRefreshInterval(const PageModel &shown,const PageModel &next);
class LivePages {
 public:
  LivePages();
  bool feed(uint8_t byte,uint32_t now);
  void inputLoss();
  const LiveView &view() const { return view_; }
 private:
  FrameParser parser_;
  protocol_page_set_t group_{};
  LiveView view_;
  void publishPage();
};
} // namespace plant
