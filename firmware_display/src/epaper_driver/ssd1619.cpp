// SSD1619 register sequence/LUTs adapted from the supplied
// HelloWorld-HINK-SSD1619/EPaperDrive.{cpp,h}; see PROVENANCE.md.
#include "ssd1619.h"
#include "../board_config.h"

namespace plant {
static const uint8_t kFullLut[] = {
  0x08,0x00,0x48,0x40,0x00,0x00,0x00,
  0x20,0x00,0x12,0x20,0x00,0x00,0x00,
  0,0,0,0,0,0,0, 0,0,0,0,0,0,0, 0,0,0,0,0,0,0,
  0x05,0x20,0x20,0x05,0x00, 0x0f,0,0,0,0,
  0x20,0x40,0x20,0x20,0x00, 0x20,0,0,0,0,
  0x05,0,0,0,0x01, 0,0,0,0,0, 0,0,0,0,0
};
static const uint8_t kPartLut[] = {
  0,0,0,0,0,0,0, 0x82,0,0,0,0,0,0, 0x50,0,0,0,0,0,0,
  0,0,0,0,0,0,0, 0,0,0,0,0,0,0,
  0x08,0x08,0,0x08,0x01, 0,0,0,0,0x01,
  0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0
};

bool makeRamWindow(Window in, RamWindow &out) {
  if (in.x0 < 0 || in.y0 < 0 || in.x1 > kPanelWidth ||
      in.y1 > kPanelHeight || in.x0 >= in.x1 || in.y0 >= in.y1)
    return false;
  out.firstByte = static_cast<uint8_t>(in.x0 / 8);
  out.lastByte = static_cast<uint8_t>((in.x1 - 1) / 8);
  out.firstGate = static_cast<uint16_t>(kPanelHeight - 1 - in.y0);
  out.lastGate = static_cast<uint16_t>(kPanelHeight - in.y1);
  out.firstRow = static_cast<uint16_t>(in.y0);
  out.rows = static_cast<uint16_t>(in.y1 - in.y0);
  return true;
}
bool Ssd1619::fail(Error reason) {
  error_ = reason;
  faulted_ = true;
  return false;
}
bool Ssd1619::idle(uint32_t timeout) {
  const uint32_t start = bus_.now();
  while (bus_.busy()) {
    if (static_cast<uint32_t>(bus_.now() - start) >= timeout)
      return fail(Error::BusyTimeout);
    bus_.waitMs(2); // Yields; the independent UART task keeps receiving.
  }
  return true;
}
bool Ssd1619::waitRefresh() {
  // Missing/stuck-low BUSY must not be reported as a successful panel update.
  const uint32_t start = bus_.now();
  while (!bus_.busy()) {
    if (static_cast<uint32_t>(bus_.now() - start) >= 250)
      return fail(Error::NoBusyPulse);
    bus_.waitMs(1);
  }
  return idle(15000);
}
void Ssd1619::reg(uint8_t cmd, const uint8_t *values, size_t length) {
  bus_.beginTransaction();
  bus_.command(cmd);
  for (size_t i = 0; i < length; ++i) bus_.data(values[i]);
  bus_.endTransaction();
}
bool Ssd1619::init(bool partial) {
  if (!started_) { bus_.begin(); started_ = true; }
  bus_.reset(false); bus_.waitMs(10);
  bus_.reset(true); bus_.waitMs(10);
  if (!idle(1000)) return false;
  const uint8_t a[] = {0x54}, b[] = {0x3b}, gates[] = {0x2b,0x01,0x00};
  const uint8_t boost[] = {0x8b,0x9c,0xd6,0x0f};
  const uint8_t gateTime[] = {0x21}, gateWidth[] = {0x06}, border[] = {0x03};
  const uint8_t direction[] = {0x01}, vcom[] = {0x00};
  const uint8_t option[] = {0,0,0,0,0x80}, update[] = {0xc7};
  const uint8_t display[] = {static_cast<uint8_t>(partial ? 0x00 : 0x40)};
  reg(0x74,a,sizeof(a)); reg(0x7e,b,sizeof(b)); reg(0x01,gates,sizeof(gates));
  reg(0x0c,boost,sizeof(boost)); reg(0x3a,gateTime,sizeof(gateTime));
  reg(0x3b,gateWidth,sizeof(gateWidth)); reg(0x3c,border,sizeof(border));
  reg(0x11,direction,sizeof(direction)); reg(0x2c,vcom,sizeof(vcom));
  reg(0x37,option,sizeof(option)); reg(0x21,display,sizeof(display));
  reg(0x22,update,sizeof(update));
  if (partial) reg(0x32,kPartLut,sizeof(kPartLut));
  else reg(0x32,kFullLut,sizeof(kFullLut));
  return idle(1000);
}
void Ssd1619::setWindow(const RamWindow &w) {
  const uint8_t x[] = {w.firstByte,w.lastByte};
  const uint8_t y[] = {static_cast<uint8_t>(w.firstGate),
    static_cast<uint8_t>(w.firstGate >> 8), static_cast<uint8_t>(w.lastGate),
    static_cast<uint8_t>(w.lastGate >> 8)};
  const uint8_t px[] = {w.firstByte};
  reg(0x44,x,sizeof(x)); reg(0x45,y,sizeof(y));
  reg(0x4e,px,sizeof(px)); reg(0x4f,y,2);
}
void Ssd1619::writeImage(const uint8_t *image, const RamWindow &w) {
  // Entry mode 0x01 advances X bytes, then decrements the gate address.
  RamWindow ram = w;
  if (PANEL_MIRROR_X) {
    ram.firstByte = kPanelWidth / 8 - 1 - w.lastByte;
    ram.lastByte = kPanelWidth / 8 - 1 - w.firstByte;
  }
  const uint16_t lastRow = w.firstRow + w.rows - 1;
  if (PANEL_MIRROR_Y) {
    // Gate H-1-y becomes gate y after reflection. Start at the higher gate.
    ram.firstGate = lastRow;
    ram.lastGate = w.firstRow;
  }
  setWindow(ram);
  bus_.beginTransaction();
  bus_.command(0x24);
  for (uint16_t row = 0; row < w.rows; ++row) {
    const uint16_t sourceRow = PANEL_MIRROR_Y ? lastRow - row : w.firstRow + row;
    const size_t offset = static_cast<size_t>(sourceRow) * (kPanelWidth / 8);
    for (int col = ram.firstByte; col <= ram.lastByte; ++col) {
      const int source = PANEL_MIRROR_X ? kPanelWidth / 8 - 1 - col : col;
      uint8_t value = image[offset + source];
      if (PANEL_MIRROR_X) {
        value = ((value & 0x55u) << 1) | ((value >> 1) & 0x55u);
        value = ((value & 0x33u) << 2) | ((value >> 2) & 0x33u);
        value = (value << 4) | (value >> 4);
      }
      bus_.data(value);
    }
    if ((row & 15u) == 15u) bus_.waitMs(1);
  }
  bus_.endTransaction();
}
bool Ssd1619::refresh(const uint8_t *image, size_t bytes, bool partial, Window w) {
  if (faulted_) return false;
  if (!image || bytes != kFrameBytes) return fail(Error::BufferSize);
  RamWindow ram;
  if (!makeRamWindow(w,ram)) return fail(Error::InvalidWindow);
  // Partial waveform requires a full-screen baseline after power/reset.
  if (!initializedFull_) partial = false;
  if (!partial && (w.x0 != 0 || w.y0 != 0 || w.x1 != kPanelWidth || w.y1 != kPanelHeight))
    return fail(Error::InvalidWindow);
  if (!init(partial)) return false;
  writeImage(image,ram);
  bus_.command(0x20);
  if (!waitRefresh()) return false;
  writeImage(image,ram); // Seed next differential refresh as in supplied sample.
  initializedFull_ = true;
  return true;
}
} // namespace plant
