#ifndef PLANT_DISPLAY_VIEW_H
#define PLANT_DISPLAY_VIEW_H
#include "canvas.h"
#include "frame_parser.h"
namespace plant {
// Front-view logical pixels. Right and bottom edges are exclusive.
struct DisplayRegion { int x, y, width, height; };
constexpr DisplayRegion kTimeRegion{296,8,96,32};
constexpr DisplayRegion kCardRegion{8,248,384,44};
const char *cardResult(const uint8_t *payload);
void drawSnapshot(Canvas &canvas, const Snapshot *snapshot, bool stale, bool rxConfigured);
void drawSelfTest(Canvas &canvas);
void drawFontTest(Canvas &canvas, const char *comparisonLabel=nullptr);
void drawCoverageTest(Canvas &canvas);
void rtcDate(uint32_t seconds,unsigned &year,unsigned &month,unsigned &day);
void formatRtc(uint32_t seconds, char *out, size_t size);
const char *stateLabel(uint8_t value);
const char *reasonLabel(uint8_t value);
const char *sourceLabel(uint8_t value);
const char *settingLabel(uint8_t step);
} // namespace plant
#endif
