#include "../../firmware_display/src/frame_parser.h"
#include "../../firmware_display/src/canvas.h"
#include "../../firmware_display/src/board_config.h"
#include "../../firmware_display/src/display_view.h"
#include "../../firmware_display/src/pages.h"
#include "../../firmware_display/src/epaper_driver/ssd1619.h"
#include "../../diagnostics/esp32_rx_locator/src/pattern_parser.h"
#include "../../firmware_display/src/live_pages.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <array>
#include <vector>
#include <string>
#include <fstream>

using namespace plant;
static std::array<uint8_t,PLANT_PAYLOAD_SIZE> payload() {
  std::array<uint8_t,PLANT_PAYLOAD_SIZE> p{};
  protocol_put_u32(p.data()+PP_RTC,844560000u);
  p[PP_STATE]=PLANT_STATE_RUNNING; p[PP_FLAGS]=PLANT_FLAG_PUMP|PLANT_FLAG_AUTHORIZED;
  p[PP_SOURCE]=PLANT_SOURCE_LARGE; p[PP_SOIL]=82; p[PP_TANK]=65;
  protocol_put_u16(p.data()+PP_TEMP10,256); p[PP_HUMIDITY]=67; p[PP_LIGHT]=PLANT_LIGHT_BRIGHT;
  protocol_put_u32(p.data()+PP_DAY_MS,125700);
  protocol_put_u16(p.data()+PP_RUN_MS,7200); protocol_put_u16(p.data()+PP_TARGET_MS,20000);
  protocol_put_u16(p.data()+PP_REMAINING_MS,12800);
  protocol_put_u32(p.data()+PP_LAST_WATER,844555555u);
  p[PP_SCHEDULE_COUNT]=3;
  for(unsigned i=0;i<3;++i) { protocol_put_u16(p.data()+PP_SCHEDULES+3*i,450+300*i); p[PP_SCHEDULES+3*i+2]=10+i*10; }
  p[PP_HANDLED]=1; p[PP_VALIDITY]=31; p[PP_CARD]=PLANT_CARD_LARGE;
  protocol_put_u16(p.data()+PP_SOIL_RAW,800); protocol_put_u16(p.data()+PP_DISTANCE_MM,200);
  protocol_put_u32(p.data()+PP_UPTIME_MS,123000);
  return p;
}
static std::array<uint8_t,PLANT_FRAME_SIZE> frame(uint16_t sequence=17) {
  std::array<uint8_t,PLANT_FRAME_SIZE> f{}; const auto p=payload();
  protocol_build(f.data(),sequence,p.data()); return f;
}
static unsigned send(FrameParser &parser,const uint8_t *data,size_t count,uint32_t &now,Snapshot &out) {
  unsigned received=0;
  for(size_t i=0;i<count;++i) received+=parser.feed(data[i],now++,out)?1:0;
  return received;
}
static void testParser() {
  static_assert(PLANT_FRAME_SIZE==61 && PLANT_PAYLOAD_SIZE==52,"Wire contract changed");
  auto good=frame(); assert(protocol_validate(good.data()));
  Snapshot output; uint32_t now=1000;
  FrameParser parser;
  const uint8_t noise[]={0,0xff,0xa5,0xa5,0x5a,0,3,99,0xa5};
  assert(send(parser,noise,sizeof(noise),now,output)==0);
  assert(send(parser,good.data(),good.size(),now,output)==1);
  assert(output.sequence==17 && !memcmp(output.payload,payload().data(),PLANT_PAYLOAD_SIZE));
  for(size_t cut=1;cut<good.size();++cut) {
    FrameParser truncated; uint32_t clock=0;
    assert(send(truncated,good.data(),cut,clock,output)==0);
    assert(send(truncated,good.data(),good.size(),clock,output)==1);
  }
  std::array<uint8_t,PLANT_PAYLOAD_SIZE> event{};
  std::array<uint8_t,PLANT_FRAME_SIZE> summary{};
  event[PE_CODE]=EV_UNKNOWN;
  event[PE_UID_LEN]=4;
  event[PE_UID]=0xa5;
  event[PE_UID+1]=0x5a;
  protocol_event_build(summary.data(),17,event.data());
  assert(protocol_event_parse(summary.data()) && !protocol_validate(summary.data()));
  assert(send(parser,summary.data(),summary.size(),now,output)==0);
  assert(send(parser,good.data(),good.size(),now,output)==1 && output.sequence==17);
  auto corrupt=good; corrupt[21]^=0x40;
  assert(send(parser,corrupt.data(),corrupt.size(),now,output)==0);
  assert(send(parser,good.data(),good.size(),now,output)==1);
  corrupt=good; corrupt[4]=255;
  assert(send(parser,corrupt.data(),corrupt.size(),now,output)==0);
  assert(send(parser,good.data(),good.size(),now,output)==1);
  auto invalidPayload=payload(); invalidPayload[PP_SOIL]=200;
  protocol_build(corrupt.data(),18,invalidPayload.data());
  assert(send(parser,corrupt.data(),corrupt.size(),now,output)==0);
  assert(send(parser,good.data(),good.size(),now,output)==1);
  FrameParser timeout; uint32_t clock=0;
  send(timeout,good.data(),20,clock,output); clock+=251;
  assert(send(timeout,good.data()+20,good.size()-20,clock,output)==0);
  assert(send(timeout,good.data(),good.size(),clock,output)==1);
  // Deterministic arbitrary noise, including embedded sync/large lengths; the
  // following intact packet must always recover without overrun or allocation.
  uint32_t rng=7;
  for(unsigned round=0;round<1000;++round) {
    for(unsigned i=0;i<round%113;++i) {
      rng=rng*1664525u+1013904223u;
      parser.feed(static_cast<uint8_t>(rng>>24),now++,output);
    }
    assert(send(parser,good.data(),good.size(),now,output)==1);
  }
  LatestSnapshot latest; output.receivedAt=100; assert(latest.accept(output));
  output.receivedAt=4900; assert(!latest.accept(output));
  assert(latest.stale(5101));
  output.sequence=65535; protocol_put_u32(output.payload+PP_UPTIME_MS,0xfffffff0u);
  output.receivedAt=0xfffffff0u; assert(latest.accept(output));
  assert(!latest.stale(16));
  output.sequence=0; protocol_put_u32(output.payload+PP_UPTIME_MS,16); assert(latest.accept(output));
  output.sequence=1; protocol_put_u32(output.payload+PP_UPTIME_MS,1); assert(latest.accept(output));
}
struct FakeBus : EpdBus {
  enum Mode { Normal, StuckHigh, StuckLow, RefreshStuck } mode=Normal;
  uint32_t tick=0,busyUntil=0; bool started=false; unsigned resets=0;
  bool transactionOpen=false;
  size_t transactionStart=0;
  unsigned transactionBegins=0,transactionEnds=0;
  std::vector<std::pair<uint8_t,std::vector<uint8_t>>> transactions;
  void begin() override { started=true; }
  void reset(bool) override { ++resets; }
  void beginTransaction() override {
    assert(started && !transactionOpen);
    transactionOpen=true; transactionStart=transactions.size(); ++transactionBegins;
  }
  void endTransaction() override {
    // One command and its complete payload must share one group.
    assert(transactionOpen && transactions.size()==transactionStart+1);
    transactionOpen=false; ++transactionEnds;
  }
  void command(uint8_t v) override {
    if(v==0x20) assert(!transactionOpen); // RAM CS must be released before refresh/BUSY.
    else assert(transactionOpen && transactions.size()==transactionStart);
    transactions.push_back({v,{}});
    if(v==0x20 && mode!=StuckLow) busyUntil=tick+(mode==RefreshStuck?20000u:30u);
  }
  void data(uint8_t v) override {
    assert(transactionOpen && transactions.size()==transactionStart+1);
    transactions.back().second.push_back(v);
  }
  bool busy() override { return mode==StuckHigh || tick<busyUntil; }
  uint32_t now() override { return tick; }
  void waitMs(uint32_t n) override { tick+=n; }
  void assertBalanced() const { assert(!transactionOpen && transactionBegins==transactionEnds); }
};
static void checkPanelWrites(const FakeBus &bus, const std::array<uint8_t,kFrameBytes> &image,
                             Window window) {
  bus.assertBalanced();
  const int firstByte = (PANEL_MIRROR_X ? kPanelWidth-window.x1 : window.x0)/8;
  const int lastByte = (PANEL_MIRROR_X ? kPanelWidth-1-window.x0 : window.x1-1)/8;
  const int top = PANEL_MIRROR_Y ? kPanelHeight-window.y1 : window.y0;
  const int bottom = PANEL_MIRROR_Y ? kPanelHeight-1-window.y0 : window.y1-1;
  const int startGate = kPanelHeight-1-top, endGate = kPanelHeight-1-bottom;
  const int stride = lastByte-firstByte+1;
  unsigned writes=0;
  bool directionSet=false, refreshed=false;
  for (size_t i=0; i<bus.transactions.size(); ++i) {
    const auto &t=bus.transactions[i];
    if (t.first==0x11) {
      assert(t.second==std::vector<uint8_t>{0x01});
      directionSet=true;
    }
    if (t.first==0x20) { assert(writes==1 && !refreshed); refreshed=true; }
    if (t.first!=0x24) continue;
    assert(directionSet && i>=4 && writes==static_cast<unsigned>(refreshed));
    auto checkReg=[&](size_t index,uint8_t cmd,std::vector<uint8_t> bytes) {
      assert(bus.transactions[index].first==cmd && bus.transactions[index].second==bytes);
    };
    checkReg(i-4,0x44,{uint8_t(firstByte),uint8_t(lastByte)});
    checkReg(i-3,0x45,{uint8_t(startGate),uint8_t(startGate>>8),uint8_t(endGate),uint8_t(endGate>>8)});
    checkReg(i-2,0x4e,{uint8_t(firstByte)});
    checkReg(i-1,0x4f,{uint8_t(startGate),uint8_t(startGate>>8)});
    assert(t.second.size()==static_cast<size_t>((bottom-top+1)*stride));
    for (int y=window.y0; y<window.y1; ++y) {
      const int ramY=PANEL_MIRROR_Y ? kPanelHeight-1-y : y;
      // The controller writes whole bytes, including pixels at unaligned edges.
      for (int x=window.x0/8*8; x<((window.x1+7)/8)*8; ++x) {
        const int ramX=PANEL_MIRROR_X ? kPanelWidth-1-x : x;
        const uint8_t sent=t.second[(ramY-top)*stride+ramX/8-firstByte];
        const uint8_t source=image[y*(kPanelWidth/8)+x/8];
        assert(((source>>(7-x%8))&1)==((sent>>(7-ramX%8))&1));
      }
    }
    ++writes;
  }
  assert(writes==2 && refreshed);
}
static void testPanel() {
  RamWindow w;
  assert(makeRamWindow({0,0,400,300},w));
  assert(w.firstByte==0 && w.lastByte==49 && w.firstGate==299 && w.lastGate==0 && w.rows==300);
  assert(makeRamWindow({399,299,400,300},w));
  assert(w.firstByte==49 && w.lastByte==49 && w.firstRow==299 && w.rows==1 && w.firstGate==0);
  assert(!makeRamWindow({0,-3,400,298},w)); // supplied sample's negative-start defect
  assert(!makeRamWindow({0,0,401,300},w));
  assert(!makeRamWindow({400,0,400,300},w));
  std::array<uint8_t,kFrameBytes> image{};
  uint32_t seed=7;
  for (auto &byte:image) {
    seed=1664525u*seed+1013904223u;
    byte=static_cast<uint8_t>(seed>>24);
  }
  FakeBus bus; Ssd1619 panel(bus);
  assert(panel.refresh(image.data(),image.size()));
  checkPanelWrites(bus,image,{0,0,kPanelWidth,kPanelHeight});
  unsigned luts=0;
  for(const auto &t:bus.transactions) {
    if(t.first==0x32) { assert(t.second.size()==70); ++luts; }
  }
  assert(luts==1);
  for (Window part : {Window{388,299,399,300}, Window{9,42,29,46}, Window{37,254,56,259}}) {
    bus.transactions.clear();
    assert(panel.refresh(image.data(),image.size(),true,part));
    checkPanelWrites(bus,image,part);
  }
  FakeBus high; high.mode=FakeBus::StuckHigh; Ssd1619 highPanel(high);
  assert(!highPanel.refresh(image.data(),image.size()));
  high.assertBalanced();
  assert(highPanel.error()==Ssd1619::Error::BusyTimeout && high.tick<=1022);
  const auto count=high.transactions.size();
  assert(!highPanel.refresh(image.data(),image.size())); assert(high.transactions.size()==count);
  high.assertBalanced();
  FakeBus low; low.mode=FakeBus::StuckLow; Ssd1619 lowPanel(low);
  assert(!lowPanel.refresh(image.data(),image.size()));
  low.assertBalanced();
  assert(lowPanel.error()==Ssd1619::Error::NoBusyPulse);
  FakeBus stuck; stuck.mode=FakeBus::RefreshStuck; Ssd1619 stuckPanel(stuck);
  assert(!stuckPanel.refresh(image.data(),image.size())); assert(stuck.tick<15100);
  stuck.assertBalanced();
  stuck.mode=FakeBus::Normal; stuck.busyUntil=0; stuckPanel.clearFault();
  assert(stuckPanel.refresh(image.data(),image.size()));
  stuck.assertBalanced();
  FakeBus invalid; Ssd1619 bad(invalid);
  assert(!bad.refresh(image.data(),1)); assert(!invalid.started);
  invalid.assertBalanced();
}
static void testCanvas(const char *previewPath, const char *comparisonLabel) {
  std::array<uint8_t,kFrameBytes+2> buffer{};
  buffer.front()=0x39; buffer.back()=0x93;
  Canvas canvas(buffer.data()+1,kFrameBytes); canvas.clear();
  assert(canvas.pixel(399,299)); assert(canvas.pixelAt(399,299));
  assert(!canvas.pixel(400,299) && !canvas.pixel(399,300) && !canvas.pixel(-1,0));
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  Canvas rotated(buffer.data()+1,kFrameBytes,true); rotated.clear(); rotated.pixel(0,0);
  assert(canvas.pixelAt(399,299)); assert(!canvas.pixelAt(0,0));
  const char *invalid="\xf0\x80\x80\x80"; assert(Canvas::nextUtf8(invalid)=='?');
  const char *partial="\xe4"; assert(Canvas::nextUtf8(partial)=='?');
  char time[32]; formatRtc(0,time,sizeof(time)); assert(!strcmp(time,"2000/01/01 00:00:00"));
  formatRtc(59u*86400u,time,sizeof(time)); assert(!strcmp(time,"2000/02/29 00:00:00"));
  formatRtc(3155759999u,time,sizeof(time)); assert(!strcmp(time,"2099/12/31 23:59:59"));
  Snapshot snapshot; const auto p=payload(); memcpy(snapshot.payload,p.data(),p.size());
  drawSnapshot(canvas,&snapshot,false,true);
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  // Every actual display string must have all its Chinese glyphs in the subset.
  for(unsigned i=0;i<=PLANT_REASON_INVALID_INPUT;++i) {
    const char *s=reasonLabel(i); while(*s) assert(Canvas::glyph(Canvas::nextUtf8(s)));
  }
  for(uint8_t i=0;i<22;++i) {
    const char *s=settingLabel(i); while(*s) assert(Canvas::glyph(Canvas::nextUtf8(s)));
  }
  const char *modeText="智慧植栽照護站資料中斷等待管理卡故障排程暫停卡/觸摸可用下次"
    "管理卡已授權正在澆水，詳情請看 LCD今日用水超額上次澆水有紀錄無紀錄"
    "土壤水箱亮暗等待刷卡刷卡成功（小水量）權限不足未知卡片無每日排程已過";
  while(*modeText) {
    const auto cp=Canvas::nextUtf8(modeText);
    assert(std::any_of(kFont24,kFont24+kFont24Count,[cp](const Glyph24 &g){return g.codepoint==cp;}));
  }
  // Every character the big-digit font is asked to draw must exist.
  for(const BigFont *f:{&kDigits48,&kDigits32}) {
    for(const char *d=(f==&kDigits48 ? "0123456789:" : "0123456789.-");*d;++d) {
      bool found=false;
      for(uint8_t i=0;i<f->count;++i) found|=f->glyphs[i].ch==*d;
      assert(found);
    }
    assert(Canvas::bigTextWidth("100",*f)==3*f->glyphs[0].width);  // fixed digit width
  }
  std::string base=previewPath?previewPath:"";
  if(base.size()>4) base.resize(base.size()-4);
  auto save=[&](const char *suffix) {
    if(!previewPath) return;
    const std::string path=suffix?base+suffix+".pbm":std::string(previewPath);
    std::ofstream out(path,std::ios::binary); assert(out);
    out<<"P4\n400 300\n";
    for(size_t i=1;i<=kFrameBytes;++i) out.put(static_cast<char>(~buffer[i]));
  };
  save(nullptr); // watering (the default payload above)
  // Exercise the layout from valid wire snapshots in logical (front-view) coordinates.
  Snapshot layout=snapshot;
  uint8_t *lp=layout.payload;
  lp[PP_STATE]=PLANT_STATE_IDLE; lp[PP_FLAGS]=0;
  lp[PP_CARD]=PLANT_CARD_UNKNOWN; lp[PP_SOURCE]=PLANT_SOURCE_NONE;
  lp[PP_SOIL]=42;
  protocol_put_u32(lp+PP_RTC,844560000u+10*3600u+24*60u);
  protocol_put_u32(lp+PP_DAY_MS,35200);
  protocol_put_u16(lp+PP_RUN_MS,0); protocol_put_u16(lp+PP_TARGET_MS,0);
  protocol_put_u16(lp+PP_REMAINING_MS,0);
  auto renderLayout=[&]() {
    assert(protocol_payload_valid(lp)); drawSnapshot(canvas,&layout,false,true);
    for (int y=0;y<kPanelHeight;++y)
      for (int x=0;x<kPanelWidth;++x)
        if (x<8 || x>=392 || y<8 || y>=292) assert(!canvas.pixelAt(x,y));
  };
  renderLayout(); save("-layout-idle");
  const auto idle=buffer;
  auto onlyRegionChanged=[&](const DisplayRegion &r) {
    bool changed=false;
    for (int y=0;y<kPanelHeight;++y) for (int x=0;x<kPanelWidth;++x) {
      const size_t index=1+y*(kPanelWidth/8)+x/8;
      if ((idle[index]^buffer[index]) & (0x80u>>(x%8))) {
        assert(x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height);
        changed=true;
      }
    }
    assert(changed);
  };
  for (const auto &r:{kTimeRegion,kCardRegion}) {
    assert(r.x%8==0 && r.width%8==0);
    for (int x=0;x<r.width;++x) {
      canvas.pixel(r.x+x,r.y,(x/4)%2==0);
      canvas.pixel(r.x+x,r.y+r.height-1,(x/4)%2==0);
    }
    for (int y=0;y<r.height;++y) {
      canvas.pixel(r.x,r.y+y,(y/4)%2==0);
      canvas.pixel(r.x+r.width-1,r.y+y,(y/4)%2==0);
    }
    char dims[24]; snprintf(dims,sizeof(dims),"%dx%d",r.width,r.height);
    if (r.y==kTimeRegion.y) {
      canvas.text24(174,47,dims);
      for (int i=0;i<=10;++i) canvas.pixel(237+i,54-i);
      canvas.rect(247,44,45,1,true);
      for (int i=0;i<=5;++i) canvas.pixel(291+i,44-i);
    }
    else canvas.text24(270,r.y+10,dims);
  }
  save("-layout-regions");
  const auto rtc=protocol_get_u32(lp+PP_RTC);
  protocol_put_u32(lp+PP_RTC,rtc+59); renderLayout(); assert(buffer==idle);
  protocol_put_u32(lp+PP_RTC,rtc+60); renderLayout(); onlyRegionChanged(kTimeRegion);
  protocol_put_u32(lp+PP_RTC,rtc);
  lp[PP_REASON]=PLANT_REASON_UNKNOWN_CARD;
  renderLayout(); onlyRegionChanged(kCardRegion); save("-layout-card-denied");
  lp[PP_REASON]=PLANT_REASON_NONE; lp[PP_CARD]=PLANT_CARD_SMALL; lp[PP_SOURCE]=PLANT_SOURCE_SMALL;
  assert(!strcmp(cardResult(lp),"等待刷卡")); // retained role and source, no active transaction
  lp[PP_STATE]=PLANT_STATE_RESERVE;
  protocol_put_u16(lp+PP_TARGET_MS,10000); protocol_put_u16(lp+PP_REMAINING_MS,10000);
  assert(!strcmp(cardResult(lp),"刷卡成功（小水量）")); renderLayout(); save("-layout-card-ok");
  lp[PP_STATE]=PLANT_STATE_RUNNING; lp[PP_FLAGS]=PLANT_FLAG_PUMP;
  renderLayout(); save("-layout-watering");
  const auto watering=buffer;
  protocol_put_u16(lp+PP_RUN_MS,2000); protocol_put_u16(lp+PP_REMAINING_MS,8000);
  renderLayout(); assert(buffer==watering);
  lp[PP_STATE]=PLANT_STATE_WAIT_ADMIN; lp[PP_FLAGS]=0; lp[PP_REASON]=PLANT_REASON_INVALID_INPUT;
  assert(!strcmp(cardResult(lp),"權限不足"));
  // One preview per screen mode; each must stay inside the frame buffer.
  auto variant=[&](const char *suffix,uint8_t state,uint8_t flags,uint8_t reason,bool stale) {
    Snapshot v=snapshot; uint8_t *q=v.payload;
    q[PP_STATE]=state; q[PP_FLAGS]=flags; q[PP_REASON]=reason;
    drawSnapshot(canvas,&v,stale,true);
    assert(buffer.front()==0x39 && buffer.back()==0x93);
    save(suffix);
  };
  variant("-idle",PLANT_STATE_IDLE,0,PLANT_REASON_NONE,false);
  variant("-idle-paused",PLANT_STATE_IDLE,PLANT_FLAG_PAUSED,PLANT_REASON_SCHEDULE_PAUSED,false);
  snapshot.payload[PP_UI_STEP]=1; protocol_put_u16(snapshot.payload+PP_UI_VALUE,730);
  variant("-setting",PLANT_STATE_CONFIG,0,PLANT_REASON_NONE,false);
  snapshot.payload[PP_SOURCE]=PLANT_SOURCE_SMALL;
  variant("-admin",PLANT_STATE_WAIT_ADMIN,0,PLANT_REASON_SOIL_WET,false);
  variant("-fault",PLANT_STATE_FAULT,0,PLANT_REASON_LOW_WATER,false);
  variant("-stale",PLANT_STATE_RUNNING,PLANT_FLAG_PUMP,PLANT_REASON_NONE,true);
  drawSnapshot(canvas,nullptr,true,false);
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  save("-nodata");
  // Edge cases: all sensors invalid, no schedule, 100 %, longest reason,
  // the save step and maximum setting values must stay inside the panel.
  Snapshot edge=snapshot; uint8_t *e=edge.payload;
  e[PP_VALIDITY]=0; e[PP_SCHEDULE_COUNT]=0; e[PP_STATE]=PLANT_STATE_IDLE; e[PP_FLAGS]=0; e[PP_REASON]=0;
  drawSnapshot(canvas,&edge,false,true); save("-edge-invalid");
  e[PP_VALIDITY]=31; e[PP_SOIL]=100; e[PP_TANK]=100; e[PP_HUMIDITY]=100; e[PP_SCHEDULE_COUNT]=3;
  protocol_put_u32(e+PP_DAY_MS,999999u);
  drawSnapshot(canvas,&edge,false,true); save("-edge-max");
  e[PP_STATE]=PLANT_STATE_WAIT_ADMIN; e[PP_REASON]=PLANT_REASON_ADMIN_TIMEOUT; drawSnapshot(canvas,&edge,false,true);
  e[PP_STATE]=PLANT_STATE_FAULT; e[PP_REASON]=PLANT_REASON_SOIL_FAIL; drawSnapshot(canvas,&edge,false,true);
  e[PP_STATE]=PLANT_STATE_CONFIG;
  for(uint8_t step=0;step<23;++step) {
    e[PP_UI_STEP]=step; protocol_put_u16(e+PP_UI_VALUE,65535u); drawSnapshot(canvas,&edge,false,true);
    protocol_put_u16(e+PP_UI_VALUE,2359u); drawSnapshot(canvas,&edge,false,true);
  }
  e[PP_STATE]=PLANT_STATE_RUNNING; e[PP_FLAGS]=PLANT_FLAG_PUMP;
  protocol_put_u16(e+PP_RUN_MS,30000u); protocol_put_u16(e+PP_TARGET_MS,30000u); protocol_put_u16(e+PP_REMAINING_MS,0);
  drawSnapshot(canvas,&edge,false,true);
  protocol_put_u16(e+PP_TARGET_MS,0); drawSnapshot(canvas,&edge,true,true);
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  drawSnapshot(canvas,&snapshot,true,true); drawSnapshot(canvas,nullptr,true,false); drawSelfTest(canvas);
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  assert(canvas.pixelAt(40,56) && !canvas.pixelAt(120,56)); // Solid then hollow, upper left.
  save("-selftest"); // Front view, before the driver's panel RAM conversion.
  // Native 32 px strokes must reach the framebuffer intact in either polarity.
  for (size_t i=0;i<kFont32Count;++i) {
    const Glyph32 &g=kFont32[i];
    const Glyph *small=Canvas::glyph(g.codepoint);
    assert(small && g.advance==2*small->advance);
    assert(i==0 || kFont32[i-1].codepoint<g.codepoint);
  }
  for (bool black : {false,true}) {
    canvas.clear();
    canvas.rect(0,0,32,32,true,!black);
    canvas.text(0,0,"權",2,black);
    const char *ch="權";
    const auto cp=Canvas::nextUtf8(ch);
    const Glyph32 *g=nullptr;
    for (size_t i=0;i<kFont32Count;++i) if (kFont32[i].codepoint==cp) g=&kFont32[i];
    assert(g);
    for (int y=0;y<32;++y)
      for (int x=0;x<32;++x)
        assert(canvas.pixelAt(x,y)==((bool(g->rows[y] & (0x80000000u>>x)))==black));
  }
  const char *messages[]={"刷卡成功","權限不足","正在澆水，詳情請看 LCD"};
  for (const char *message:messages) {
    assert(Canvas::textWidth(message,2)<=kPanelWidth);
    for (const char *p=message;*p;) {
      const auto cp=Canvas::nextUtf8(p);
      assert(std::any_of(kFont32,kFont32+kFont32Count,[cp](const Glyph32 &g) {
        return g.codepoint==cp;
      }));
    }
  }
  const char *small="智慧植栽照護站 當日用水 土壤 水箱";
  for (const char *p=small;*p;) assert(Canvas::glyph(Canvas::nextUtf8(p)));
  assert(Canvas::glyph(comparisonLabel ? *comparisonLabel : 'B'));
  drawFontTest(canvas,comparisonLabel);
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  save("-font-sample");
  if (comparisonLabel) save("-compare");
  drawCoverageTest(canvas);
  assert(buffer.front()==0x39 && buffer.back()==0x93);
  // Every labelled region must include both polarities, not an empty third.
  for (int region=0;region<6;++region) {
    const int x=(region%2)*200+5, y=(region/2)*100+5;
    assert(canvas.pixelAt(x,y));
    assert(!canvas.pixelAt(x+10,y));
  }
  assert(canvas.pixelAt(0,0) && canvas.pixelAt(399,0));
  assert(canvas.pixelAt(0,299) && canvas.pixelAt(399,299));
  const char *coverageLabels="01 左上02 右上03 左中04 右中05 左下06 右下";
  while(*coverageLabels) assert(Canvas::glyph(Canvas::nextUtf8(coverageLabels)));
}
static std::string pattern(uint16_t seq) {
  char s[32]; snprintf(s,sizeof(s),"PLANT-RX,%04X",seq);
  const uint16_t crc=protocol_crc16(reinterpret_cast<const uint8_t *>(s),13);
  snprintf(s+13,sizeof(s)-13,"*%04X\r\n",crc); return s;
}
static void testPattern() {
  PatternParser parser; uint32_t now=0; uint16_t sequence=0; unsigned received=0;
  for(unsigned n=0;n<100;++n) for(unsigned char ch:pattern(static_cast<uint16_t>(n)))
    if(parser.feed(ch,now++,sequence)) { assert(sequence==n); ++received; }
  assert(received==100);
  auto bad=pattern(200); bad[10]='X';
  for(unsigned char ch:bad) assert(!parser.feed(ch,now++,sequence));
  auto good=pattern(0xffff);
  for(unsigned char ch:good) if(parser.feed(ch,now++,sequence)) ++received;
  assert(received==101 && sequence==0xffff);
  for(size_t cut=1;cut<good.size();++cut) {
    PatternParser truncated; uint32_t clock=0; unsigned count=0;
    for(size_t i=0;i<cut;++i) assert(!truncated.feed(good[i],clock++,sequence));
    for(unsigned char ch:good) count+=truncated.feed(ch,clock++,sequence)?1:0;
    assert(count==1);
  }
}
static void testPages(const char *base) {
  std::array<uint8_t,kFrameBytes> bits{}, old{};
  Canvas c(bits.data());
  auto in=[](Window r,int x,int y) { return x>=r.x0 && x<r.x1 && y>=r.y0 && y<r.y1; };
  auto confined=[&](Window a,Window b) {
    assert(bits!=old && a.x0%8==0 && a.x1%8==0 && b.x0%8==0 && b.x1%8==0);
    for (int y=0;y<300;++y) for (int x=0;x<400;++x)
      if ((bits[y*50+x/8]^old[y*50+x/8]) & (128u>>(x%8))) assert(in(a,x,y)||in(b,x,y));
  };
  for (int n=1;n<=18;++n) {
    auto m=samplePage(static_cast<Page>(n));
    drawPage(c,m);
    for (int y=0;y<300;++y) for (int x=0;x<400;++x)
      if (x<8 || x>=392 || y<8 || y>=292) assert(!c.pixelAt(x,y));
    if (base) {
      std::ofstream out(std::string(base)+"-page-"+std::to_string(n)+".pbm",std::ios::binary);
      assert(out); out<<"P4\n400 300\n";
      for (auto byte:bits) out.put(static_cast<char>(~byte));
    }
    for (int dest=0;dest<selectionCount(m.page);++dest) {
      if (dest==m.selection) continue;
      old=bits;
      uint8_t previous=m.selection;
      m.selection=static_cast<uint8_t>(dest);
      drawSelection(c,m,previous);
      const auto partial=bits;
      drawPage(c,m);
      assert(partial==bits);
      confined(selectionWindow(m.page,previous),selectionWindow(m.page,m.selection));
    }
  }
  PageModel m=samplePage(Page::Idle);
  drawPage(c,m); old=bits; ++m.minute; drawPage(c,m); confined(kPageClock,kPageClock);
  old=bits; m.swipe=Swipe::Denied; drawPage(c,m); confined(kPageSwipe,kPageSwipe);
  // The warning appears exactly at 80%. A zero allowance must never divide by zero.
  m.used=95; drawPage(c,m);
  auto warningPixels=[&]() {
    int count=0;
    for (int y=223;y<231;++y) for (int x=362;x<380;++x) count+=c.pixelAt(x,y);
    return count;
  };
  assert(warningPixels()==0);
  m.used=96; drawPage(c,m); assert(warningPixels()>0);
  m.used=120; drawPage(c,m); old=bits; m.used=125; drawPage(c,m);
  assert(bits!=old && c.pixelAt(353,234));
  m.quota=0; drawPage(c,m); assert(c.pixelAt(353,234));
  m.used=0; drawPage(c,m); assert(!c.pixelAt(353,234));
  m=samplePage(Page::Attention); m.alert=Alert::SoilSensor; drawPage(c,m);
  m.alert=Alert::TankSensor; drawPage(c,m);
}
// Exercise the same byte stream, assembly and publication used by the UART task.
static void testLivePages() {
  LivePages rx;
  uint32_t now=100;
  using Payload=std::array<uint8_t,PLANT_PAYLOAD_SIZE>;
  using Frame=std::array<uint8_t,PLANT_FRAME_SIZE>;
  std::array<uint8_t,kFrameBytes+2> guarded{};
  guarded.front()=0x36; guarded.back()=0x91;
  Canvas canvas(guarded.data()+1,kFrameBytes);
  auto draw=[&](const PageModel &m) {
    drawPage(canvas,m);
    assert(guarded.front()==0x36 && guarded.back()==0x91);
    for (int y=0;y<300;++y) for (int x=0;x<400;++x)
      if (x<8 || x>=392 || y<8 || y>=292) assert(!canvas.pixelAt(x,y));
  };
  auto deliver=[&](const Frame &f) {
    unsigned valid=0;
    for (auto byte:f) valid+=rx.feed(byte,now++);
    return valid;
  };
  auto pageFrame=[](uint16_t seq,const Payload &p) {
    Frame f{}; protocol_page_build(f.data(),seq,p.data()); return f;
  };
  auto model=[&]() { return rx.view().at(now); };
  assert(model().page==Page::Boot && rx.view().at(60000).page==Page::Boot);
  assert(rx.view().at(60001).page==Page::Offline);
  assert(deliver(frame())==1 && model().page==Page::Boot && model().soil==82);
  Payload event{}; Frame summary{};
  event[PE_LAST_MODE]=MODE_SMALL; event[PE_LAST_SOURCE]=ORIGIN_CARD;
  protocol_put_u32(event.data()+PE_LAST_RTC,86400+3600);
  protocol_put_u16(event.data()+PE_LAST_CARD,65535);
  protocol_event_build(summary.data(),77,event.data());
  assert(deliver(summary)==1 && model().lastMinute==60 && model().lastCard==65535);

  Payload h{};
  h[PG_SELECTION]=5; h[PG_DETAIL]=2; h[PG_ITEM]=6; h[PG_EDIT]=1;
  h[PG_ROLE]=4; h[PG_SECONDS]=30; h[PG_WAIT]=12; h[PG_SMART]=9;
  h[PG_CARDS]=63; h[PG_CARD_MAX]=63;
  protocol_put_u16(h.data()+PG_ACTOR,65001);
  protocol_put_u16(h.data()+PG_VALUE,30);
  protocol_put_u16(h.data()+PG_LOGS,731); protocol_put_u16(h.data()+PG_LOG_MAX,744);
  protocol_put_u32(h.data()+PG_USED,35000); protocol_put_u16(h.data()+PG_LIMIT,120);
  h[50]=68; h[51]=8;
  for (unsigned screen=1;screen<SCREEN_COUNT;++screen) {
    Payload p=h; p[PG_SCREEN]=static_cast<uint8_t>(screen);
    p[PG_REASON]=screen==SCREEN_LOW_APPROVE ? PLANT_REASON_LOW_WATER : PLANT_REASON_SOIL_WET;
    if (screen==SCREEN_LOW_APPROVE) { protocol_put_u16(p.data()+PG_ACTOR,0); p[PG_MODE]=MODE_TOUCH; }
    if (screen==SCREEN_USER) { protocol_put_u16(p.data()+28,84); p[48]=8; }
    if (screen==SCREEN_ADD || screen==SCREEN_DELETE || screen==SCREEN_RESULT) {
      p[48]=screen==SCREEN_ADD ? 3 : 5; p[28]=0xa3; p[29]=0xf2; p[30]=2;
      protocol_put_u16(p.data()+31,65535); p[33]=1;
    }
    if (screen==SCREEN_PARAMS) {
      const uint8_t raw[]=PAR_DEFAULTS;
      memcpy(p.data()+PG_DATA,raw,sizeof(raw)); p[PG_ITEM]=PAR_TOUCH;
    }
    p[41]=117;p[42]=81;p[43]=PAR_TOUCH_BIT;
    if (screen==SCREEN_SETTINGS) {
      protocol_put_u16(p.data()+SET_CLOCK,2026); p[SET_CLOCK+2]=12; p[SET_CLOCK+6]=59;
      p[SET_COUNT]=1; p[SET_SMALL]=11; p[SET_LARGE]=23;
      protocol_put_u16(p.data()+SET_SLOTS,750); p[SET_SLOTS+2]=10;
      protocol_put_u16(p.data()+SET_DRY,812); protocol_put_u16(p.data()+SET_FULL,40);
      p[SET_TARGET]=60; p[SET_TENTHS]=15; p[SET_FAULT]=PLANT_REASON_LOW_WATER;
    }
    if (screen==SCREEN_PAUSED) {
      protocol_put_u16(p.data()+28,65535); protocol_put_u32(p.data()+30,8*3600+15*60);
    }
    bool list=screen==SCREEN_HISTORY || screen==SCREEN_CARD_HISTORY || screen==SCREEN_CARDS;
    if (list) protocol_list_header(p.data(),screen==SCREEN_HISTORY ? 1 : 2,744,726);
    Page previous=model().page;
    assert(deliver(pageFrame(screen,p))==1);
    if (list) {
      assert(model().page==previous);
      for (unsigned part : {3u,1u,5u,4u,2u}) {
        Payload r{}; r[PG_SCREEN]=p[PG_SCREEN]; r[PG_PART]=part;
        uint8_t *data=r.data()+ROW_DATA;
        if (screen==SCREEN_CARDS) {
          protocol_put_u16(data,60000+part); data[CARD_ROW_ROLE]=4;
          data[CARD_ROW_UID]=0xb9; data[CARD_ROW_UID+1]=part;
        } else {
          protocol_put_u16(data+PE_ACTOR,60000+part);
          protocol_put_u16(data+PE_TARGET,40000+part);
          data[PE_CODE]=screen==SCREEN_HISTORY ? EV_WATER : EV_UNKNOWN;
          data[PE_MODE]=MODE_SMART; protocol_put_u16(data+PE_MS,7000);
          data[PE_UID_LEN]=10; data[PE_UID+7]=0xab; data[PE_UID+8]=0xfe; data[PE_UID+9]=part;
          protocol_put_u32(data+PE_RTC,part==1 ? TIME_UNKNOWN : 86400+10*3600);
        }
        assert(deliver(pageFrame(screen,r))==1);
        if (part!=2) { assert(deliver(summary)==1 && model().page==previous); }
      }
    }
    PageModel m=model(); draw(m);
    assert(m.page==(screen==SCREEN_LOW_APPROVE ? Page::Approval : screen==SCREEN_RESULT ?
                    Page::Result : screen==SCREEN_PARAMS ? Page::Parameters : static_cast<Page>(screen)));
    assert(m.customMax==117 && m.choiceTimeout==81 && !m.lowForce && m.touchEnabled);
    if(screen==SCREEN_PARAMS)assert(m.parameters[PAR_IDLE]==60 && m.parameters[PAR_TOUCH]==1);
    assert(m.logCount==731 && m.logCapacity==744 && m.soil==68 && m.tank==8 && !m.waiting);
    if (list) {
      assert(m.pageNumber==146 && m.pageCount==149 && m.selection==1 && m.rowCount==5);
      if (screen==SCREEN_CARDS) assert(m.cards[4].number==60005 && m.cards[4].uidSuffix==0xb905);
      else {
        assert(m.logs[4].card==60005 && m.logs[4].target==40005 && m.logs[4].uid==0xabfe05);
        assert(m.logs[0].minute==65535 && m.logs[1].minute==600 && m.logs[2].seconds==7);
        assert(m.logs[2].action==(screen==SCREEN_HISTORY ? Action::Smart : Action::UnknownCard));
      }
    }
    if (screen==SCREEN_MENU) assert(m.selection==5 && m.used==35 && m.card==65001);
    if (screen==SCREEN_CLASS) assert(m.selection==2);
    if (screen==SCREEN_USER) assert(m.allowance==84 && m.smartSeconds==9);
    if (screen==SCREEN_LOW_APPROVE) assert(m.card==0 && m.reason==PLANT_REASON_LOW_WATER && m.remaining==12);
    if (screen==SCREEN_FORCE) assert(m.input==30);
    if (screen==SCREEN_ADD || screen==SCREEN_DELETE) assert(m.card==65535 && m.uidSuffix==0xa3f2);
    if (screen==SCREEN_SETTINGS) {
      assert(m.slots[0].minute==750 && m.slots[0].seconds==10 && m.slotCount==1 && m.largeSeconds==23);
      assert(m.settings.year==2026 && m.settings.month==12 && m.settings.second==59);
      assert(m.settings.dry==812 && m.settings.full==40 && m.settings.target==60 && m.settings.tenths==15);
      assert(m.settings.fault==PLANT_REASON_LOW_WATER && m.selection==m.item && m.used==35);
      // Every editor item, browsing and editing, renders inside the panel with known glyphs.
      for (uint8_t item=0;item<26;++item) for (bool editing : {false,true}) {
        m.item=item; m.selection=item; m.editing=editing; m.input=65535; draw(m);
      }
      m.settings.fault=200; draw(m);
    }
    if (screen==SCREEN_PAUSED) assert(m.pauseCard==65535 && m.pauseMinute==495);
  }

  h[PG_SCREEN]=SCREEN_HISTORY;
  auto row=[](uint8_t screen,uint8_t index,uint16_t actor) {
    Payload r{}; r[PG_SCREEN]=screen; r[PG_PART]=index; r[ROW_DATA+PE_CODE]=EV_ADD;
    protocol_put_u16(r.data()+ROW_DATA+PE_ACTOR,actor); return r;
  };
  protocol_list_header(h.data(),0,1,0);
  assert(deliver(pageFrame(65535,h))==1);
  assert(deliver(pageFrame(65535,row(SCREEN_HISTORY,1,311)))==1 && model().logs[0].card==311);
  protocol_list_header(h.data(),0,9,5);
  assert(deliver(pageFrame(0,h))==1);
  assert(deliver(pageFrame(0,row(SCREEN_HISTORY,2,512)))==1);
  assert(deliver(pageFrame(0,row(SCREEN_HISTORY,2,999)))==1); // Duplicate.
  assert(deliver(pageFrame(65535,row(SCREEN_HISTORY,1,999)))==1); // Late group.
  assert(deliver(pageFrame(0,row(SCREEN_CARD_HISTORY,1,999)))==1);
  now+=1001;
  assert(model().waiting && model().pageNumber==1 && model().rowCount==1 && model().logs[0].card==311);
  draw(model());
  for (uint8_t part : {4,1,3}) assert(deliver(pageFrame(0,row(SCREEN_HISTORY,part,510+part)))==1);
  assert(!model().waiting && model().pageNumber==2 && model().rowCount==4 && model().logs[1].card==512);
  protocol_list_header(h.data(),0,0,0);
  assert(deliver(pageFrame(1,h))==1 && model().rowCount==0 && !model().waiting);
  // Each packet type must reject CRC and version errors without renewing the link.
  uint32_t last=rx.view().lastValid;
  for (auto f : {frame(),summary,pageFrame(1,h),pageFrame(1,row(SCREEN_HISTORY,1,42))}) {
    f[59]^=1; assert(deliver(f)==0);
    f[2]=2; protocol_put_u16(f.data()+59,protocol_crc16(f.data()+2,57));
    assert(deliver(f)==0);
  }
  assert(rx.view().lastValid==last && rx.view().at(last+60000).page==Page::History);
  now=last+60001; assert(model().page==Page::Offline); draw(model());
  h[PG_SCREEN]=SCREEN_FORCE;
  assert(deliver(pageFrame(0,h))==1 && model().page==Page::Force);
  PageModel changed=model(); changed.input++;
  assert(liveRefreshInterval(model(),changed)>=3000);
  changed.page=Page::Menu; assert(liveRefreshInterval(model(),changed)==3000);
  now=UINT32_MAX-40; assert(deliver(summary)==1 && model().page==Page::Force);
}
static void testChangedWindow() {
  static uint8_t a[kFrameBytes],b[kFrameBytes];
  Window w{1,2,3,4};
  memset(a,0xff,sizeof(a)); memcpy(b,a,sizeof(b));
  assert(!changedWindow(a,b,w) && w.x0==1 && w.y1==4); // identical frames keep the window
  a[120*50+37/8]^=0x80>>(37%8);
  assert(changedWindow(a,b,w) && w.x0==32 && w.y0==120 && w.x1==40 && w.y1==121);
  a[5*50+390/8]^=1; a[299*50]^=1;
  assert(changedWindow(a,b,w) && w.x0==0 && w.y0==5 && w.x1==392 && w.y1==300);
  RamWindow ram; assert(makeRamWindow(w,ram));
}
int main(int argc,char **argv) {
  testParser(); testPanel(); testCanvas(argc>1?argv[1]:nullptr,argc>2?argv[2]:nullptr); testPattern();
  testLivePages(); testPages(argc==2?argv[1]:nullptr); testChangedWindow();
  puts("display: parser, panel, canvas/font/date, locator, 20 wire screens (01-04), atomic lists, timeout/recovery, 18 pages, quota and partial windows PASS");
}
