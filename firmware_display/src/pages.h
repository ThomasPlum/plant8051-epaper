#pragma once
#include "canvas.h"

namespace plant {
enum class Page : uint8_t {
  Idle=1, Watering, Attention, Approval, UserMode, Menu, History, Cards,
  AddCard, DeleteCard, Schedule, Paused, Offline, Boot, Category, CardHistory, Force, Parameters, Result
};
enum class Role : uint8_t { User, Small, Large, Pause, Admin };
enum class Action : uint8_t { Small, Scheduled, Smart, Denied, Added, Deleted, Changed, Parameter, UnknownCard, Large, Custom, Touch, Forced, Stopped, Paused, Water, None };
enum class Actor : uint8_t { Card, Schedule, Unknown, Touch };
enum class Alert : uint8_t { LowTank, SoilSensor, TankSensor, Other };
enum class Swipe : uint8_t { Ready, Accepted, Denied };
struct Date { uint8_t month, day; };
struct Slot { uint16_t minute; uint8_t seconds; };
struct LogRow {
  Date date;
  uint16_t minute;
  Actor actor;
  uint16_t card;
  Action action;
  uint16_t target;
  uint8_t seconds;
  uint32_t uid = 0;
  bool hasUid = false;
};
struct CardRow { uint16_t number; uint16_t uidSuffix; Role role; Date added; };
// Settings draft from SCREEN_SETTINGS (clock, calibration, smart, saved fault).
struct Settings {
  uint16_t year; uint8_t month, day, hour, minute, second;
  uint16_t dry, wet, empty, full;
  uint8_t target, tenths, fault;
};

// Plain value fields; times use minutes since midnight and temperature is in tenths.
struct PageModel {
  Page page;
  Date date;
  uint16_t minute, lastMinute, nextMinute, pauseMinute;
  uint8_t weekday, soil, tank, humidity;
  int16_t temp10;
  bool bright, lightKnown;
  uint32_t used;
  uint16_t quota;
  uint16_t card, lastCard, pauseCard, input, allowance;
  uint8_t requestSeconds, remaining, timeout, mode, reason, state, lastSource;
  uint8_t smallSeconds, largeSeconds, smartSeconds, customMax, choiceTimeout;
  Role role;
  Alert alert;
  Swipe swipe;
  uint8_t cardCount, cardCapacity, adminRemaining;
  uint16_t logCount, logCapacity;
  uint16_t pageNumber, pageCount;
  uint8_t selection, rowCount, category, subpage, item, detail, slotCount;
  bool waiting, editing, lowForce, touchEnabled;
  uint16_t parameters[13];
  uint16_t uidSuffix;
  Slot slots[3];
  Settings settings;
  LogRow logs[5];
  CardRow cards[5];
};
PageModel samplePage(Page page);
void drawPage(Canvas &c, const PageModel &model);

// Logical coordinates, exclusive right/bottom, aligned to RAM bytes.
constexpr Window kPageClock{16, 12, 120, 54};
constexpr Window kPageSwipe{8, 252, 392, 292};
Window selectionWindow(Page page, uint8_t index);
uint8_t selectionCount(Page page);
// Redraw just the old and new selected cells/rows in the existing framebuffer.
void drawSelection(Canvas &c, const PageModel &model, uint8_t previous);
// Byte-aligned framebuffer box covering every differing pixel; false when identical.
bool changedWindow(const uint8_t *now, const uint8_t *before, Window &out);
} // namespace plant
