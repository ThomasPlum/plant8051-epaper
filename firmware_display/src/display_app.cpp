#include "display_app.h"
#include <Arduino.h>
#include "board_config.h"
#include "frame_parser.h"
#include "display_view.h"
#include "live_pages.h"
#include "uart_rx_only.h"
#include "epaper_driver/arduino_bus.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <string.h>

namespace {
plant::RxOnlyUart input;
plant::ArduinoEpdBus bus;
plant::Ssd1619 panel(bus);
uint8_t framebuffer[plant::kFrameBytes];
QueueHandle_t publications = nullptr;
bool uartReady=false, shown=false, liveEnabled=DISPLAY_PANEL_VERIFIED;
plant::PageModel lastModel{};
uint8_t displayedPixels[plant::kFrameBytes];
plant::LiveView live=plant::LivePages().view();
uint32_t lastRefresh = 0;
unsigned partials = 0;
// Live updates redraw only the changed box; a full refresh every N clears ghosting.
constexpr unsigned kLivePartialLimit = 10;
unsigned livePartials = 0;

char command[40]; size_t commandLength = 0;
bool commandOverflow = false;
enum class PanelTest { None, Self, Font, Clear, Stream };
PanelTest requestedTest = PanelTest::None;
plant::PageModel preview{};
bool previewActive=false, previewDirty=false, previewBaseline=false;
uint8_t displayedSelection=0;

// PAGE and SELECT are explicit display-only diagnostics, like SELFTEST.
bool numberCommand(const char *prefix,unsigned limit,uint8_t &value) {
  const size_t n=strlen(prefix);
  if (strncmp(command,prefix,n)!=0) return false;
  const char *p=command+n;
  unsigned v=0;
  if (!*p) return false;
  for (;*p;++p) {
    if (*p<'0' || *p>'9') return false;
    v=v*10+(*p-'0');
    if (v>limit) return false;
  }
  if (!v) return false;
  value=static_cast<uint8_t>(v);
  return true;
}
void showPreview() {
  if (!previewDirty || panel.faulted()) return;
  previewDirty=false;
  plant::Canvas c(framebuffer,sizeof(framebuffer),DISPLAY_ROTATE_180);
  const bool partial=previewBaseline && DISPLAY_PARTIAL_VERIFIED && partials+2<=9;
  bool okay=true;
  if (partial) {
    plant::drawSelection(c,preview,displayedSelection);
    const uint8_t indices[]={displayedSelection,preview.selection};
    for (uint8_t i:indices) {
      plant::Window w=plant::selectionWindow(preview.page,i);
      if (DISPLAY_ROTATE_180) w={400-w.x1,300-w.y1,400-w.x0,300-w.y0};
      if (!panel.refresh(framebuffer,sizeof(framebuffer),true,w)) { okay=false; break; }
    }
  } else {
    plant::drawPage(c,preview);
    okay=panel.refresh(framebuffer,sizeof(framebuffer),false);
  }
  previewBaseline=okay;
  displayedSelection=preview.selection;
  partials=partial && okay ? partials+2 : 0;
  shown=false;
  lastRefresh=millis();
  Serial.printf("PAGE %u transfer=%s\n",unsigned(preview.page),okay?"completed":"FAILED");
}

void receiveTask(void *) {
  plant::LivePages receiver;
  uint8_t bytes[128];
  for (;;) {
    if (input.takeInputLoss()) receiver.inputLoss();
    const int count=input.read(bytes,sizeof(bytes),20);
    const uint32_t now=millis();
    for (int i=0;i<count;++i)
      if (receiver.feed(bytes[i],now)) xQueueOverwrite(publications,&receiver.view());
  }
}
void readConsole() {
  while (Serial.available()) {
    const int ch=Serial.read();
    if (ch=='\r') continue;
    if (ch=='\n') {
      if (commandOverflow) {
        Serial.println("Command too long; discarded.");
        commandLength=0; commandOverflow=false; continue;
      }
      command[commandLength]=0;
      uint8_t choice;
      if (numberCommand("PAGE ",static_cast<uint8_t>(plant::Page::Parameters),choice)) {
        preview=plant::samplePage(static_cast<plant::Page>(choice));
        previewActive=previewDirty=true; previewBaseline=false;
      } else if (previewActive && numberCommand("SELECT ",plant::selectionCount(preview.page),choice)) {
        preview.selection=choice-1;
        previewDirty=!previewBaseline || preview.selection!=displayedSelection;
      } else if (!strcmp(command,"LIVE")) {
        previewActive=previewDirty=previewBaseline=false; shown=false; partials=0; liveEnabled=true;
      } else if (!strcmp(command,"SELFTEST")) requestedTest=PanelTest::Self;
      else if (!strcmp(command,"FONTTEST")) requestedTest=PanelTest::Font;
      else if (!strcmp(command,"CLEARTEST")) requestedTest=PanelTest::Clear;
      else if (!strcmp(command,"STREAMTEST")) requestedTest=PanelTest::Stream;
      else if (!strcmp(command,"STATUS")) {
        Serial.printf("RX=%d active=%u inv=%u panel_verified=%u fault=%u last_refresh_ms=%lu\n",
          DISPLAY_UART_RX_GPIO,uartReady,input.inverted(),DISPLAY_PANEL_VERIFIED,static_cast<unsigned>(panel.error()),
          static_cast<unsigned long>(lastRefresh));
      } else if (!strcmp(command,"PANEL_RETRY")) {
        panel.clearFault(); shown=false; partials=0; previewBaseline=false; previewDirty=previewActive;
        Serial.println("Explicit panel retry requested; hardware validation is still required.");
      } else Serial.println("Commands: STATUS, SELFTEST, FONTTEST, CLEARTEST, STREAMTEST, PANEL_RETRY, PAGE 1..18, SELECT n, LIVE");
      commandLength=0;
      if (requestedTest!=PanelTest::None) return;
    } else if (!commandOverflow && commandLength+1<sizeof(command)) command[commandLength++]=static_cast<char>(ch);
    else commandOverflow=true;
  }
}

}
void plantDisplaySetup() {
  Serial.begin(115200);
  Serial.println("8051 display endpoint. No control logic, no Wi-Fi, no external UART TX.");
  Serial.println("Unknown RX=-1 is disabled. Commands: STATUS, SELFTEST, FONTTEST, CLEARTEST, STREAMTEST, PANEL_RETRY");
  publications=xQueueCreate(1,sizeof(plant::LiveView));
  if (publications && DISPLAY_UART_RX_GPIO>=0 && input.begin(DISPLAY_UART_RX_GPIO, DISPLAY_UART_RX_INVERT)) {
    uartReady=xTaskCreatePinnedToCore(receiveTask,"display_rx",4096,nullptr,2,nullptr,0)==pdPASS;
    if (!uartReady) input.stop();
  }
  if (!uartReady) Serial.println("External UART disabled/unconfigured; do not guess RX GPIO.");
  if (!DISPLAY_PANEL_VERIFIED)
    Serial.println("Automatic panel output disabled at boot. LIVE starts synchronized display.");
}
void plantDisplayLoop() {
  readConsole();
  if (requestedTest!=PanelTest::None) {
    previewActive=previewDirty=previewBaseline=false;
    const PanelTest test=requestedTest;
    requestedTest=PanelTest::None;
    const bool streamTest=test==PanelTest::Stream;
    if (panel.faulted()) {
      if (test==PanelTest::Font)
        Serial.printf("FONTTEST transfer=FAILED error=%u\n",static_cast<unsigned>(panel.error()));
      Serial.println("Panel fault latched; inspect BUSY/wiring before PANEL_RETRY.");
    } else {
      plant::Canvas c(framebuffer,sizeof(framebuffer),DISPLAY_ROTATE_180);
      if (test==PanelTest::Clear || streamTest) {
        const char *testName=streamTest?"STREAMTEST":"CLEARTEST";
        bus.setStreamTransactions(streamTest);
        // Match the supplied example's explicit white baseline before drawing.
        c.clear();
        const uint32_t clearStart=millis();
        const bool cleared=panel.refresh(framebuffer,sizeof(framebuffer),false);
        Serial.printf("%s clear=%s error=%u elapsed_ms=%lu\n",testName,
          cleared?"completed":"FAILED",static_cast<unsigned>(panel.error()),
          static_cast<unsigned long>(millis()-clearStart));
        if (cleared) {
          delay(1000);
          plant::drawCoverageTest(c);
          const uint32_t patternStart=millis();
          const bool drawn=panel.refresh(framebuffer,sizeof(framebuffer),false);
          Serial.printf("%s pattern=%s error=%u elapsed_ms=%lu; inspect regions 01-06 physically.\n",testName,
            drawn?"completed":"FAILED",static_cast<unsigned>(panel.error()),
            static_cast<unsigned long>(millis()-patternStart));
        } else Serial.printf("%s pattern=skipped; clear failed, fault remains latched.\n",testName);
        bus.setStreamTransactions(false);
      } else {
        if (test==PanelTest::Font) plant::drawFontTest(c);
        else plant::drawSelfTest(c);
        const bool okay=panel.refresh(framebuffer,sizeof(framebuffer),false);
        Serial.printf("%s transfer=%s error=%u%s\n",test==PanelTest::Font?"FONTTEST":"SELFTEST",
          okay?"completed":"FAILED",static_cast<unsigned>(panel.error()),
          test==PanelTest::Font?"":"; inspect all four corners and image physically.");
      }
      shown=false; lastRefresh=millis(); partials=0;
    }
  }
  if (previewActive) { showPreview(); delay(20); return; }
  if (!liveEnabled || panel.faulted()) { delay(20); return; }
  static bool dirty=true;
  if (publications && xQueueReceive(publications,&live,0)==pdTRUE) dirty=true;
  const uint32_t now=millis();
  const plant::PageModel model=live.at(now);
  const uint32_t interval=plant::liveRefreshInterval(lastModel,model);
  const bool timedChange=model.waiting!=lastModel.waiting || model.page!=lastModel.page;
  if (shown && ((!dirty && !timedChange) || now-lastRefresh<interval)) { delay(20); return; }
  dirty=false;
  plant::Canvas c(framebuffer,sizeof(framebuffer),DISPLAY_ROTATE_180);
  plant::drawPage(c,model);
  if (!shown || memcmp(framebuffer,displayedPixels,sizeof(framebuffer))!=0) {
    const plant::Window full{0,0,plant::kPanelWidth,plant::kPanelHeight};
    plant::Window box=full;
    // Page switches and large changes use the full waveform; small changes refresh their box.
    bool partial=DISPLAY_PARTIAL_VERIFIED && shown && model.page==lastModel.page &&
      livePartials<kLivePartialLimit && plant::changedWindow(framebuffer,displayedPixels,box) &&
      (box.x1-box.x0)*(box.y1-box.y0)*2<plant::kPanelWidth*plant::kPanelHeight;
    if (!partial) box=full;
    if (panel.refresh(framebuffer,sizeof(framebuffer),partial,box)) {
      memcpy(displayedPixels,framebuffer,sizeof(framebuffer));
      shown=true;
      livePartials=partial ? livePartials+1 : 0;
    } else Serial.printf("Panel fault=%u. UART reception continues.\n",static_cast<unsigned>(panel.error()));
    lastRefresh=millis();
  }
  lastModel=model;
  delay(20);
}
