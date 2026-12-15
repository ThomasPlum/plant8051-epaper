#ifndef PLANT_SSD1619_H
#define PLANT_SSD1619_H
#include <stddef.h>
#include <stdint.h>

namespace plant {
constexpr int kPanelWidth = 400;
constexpr int kPanelHeight = 300;
constexpr size_t kFrameBytes = kPanelWidth * kPanelHeight / 8;
struct Window {
  int x0, y0, x1, y1; // Logical pixels; x1/y1 are exclusive.
};
struct RamWindow {
  uint8_t firstByte, lastByte;
  uint16_t firstGate, lastGate;
  uint16_t firstRow, rows;
};
// Validates before conversion to unsigned and expands X to whole bytes.
bool makeRamWindow(Window in, RamWindow &out);

class EpdBus {
 public:
  virtual ~EpdBus() = default;
  virtual void begin() = 0;
  virtual void reset(bool high) = 0;
  // Optional command/data grouping; byte-oriented buses retain their behavior.
  virtual void beginTransaction() {}
  virtual void endTransaction() {}
  virtual void command(uint8_t value) = 0;
  virtual void data(uint8_t value) = 0;
  virtual bool busy() = 0;
  virtual uint32_t now() = 0;
  virtual void waitMs(uint32_t duration) = 0;
};

class Ssd1619 {
 public:
  enum class Error { None, InvalidWindow, BufferSize, BusyTimeout, NoBusyPulse };
  explicit Ssd1619(EpdBus &bus) : bus_(bus) {}
  bool refresh(const uint8_t *image, size_t bytes, bool partial = false,
               Window window = {0, 0, kPanelWidth, kPanelHeight});
  Error error() const { return error_; }
  bool faulted() const { return faulted_; }
  // Explicit maintenance action only; automatic refresh never clears a fault.
  void clearFault() { error_ = Error::None; faulted_ = false; initializedFull_ = false; }
 private:
  EpdBus &bus_;
  Error error_ = Error::None;
  bool faulted_ = false;
  bool started_ = false;
  bool initializedFull_ = false;
  bool fail(Error reason);
  bool idle(uint32_t timeout);
  bool waitRefresh();
  bool init(bool partial);
  void reg(uint8_t command, const uint8_t *data, size_t length);
  void setWindow(const RamWindow &window);
  void writeImage(const uint8_t *image, const RamWindow &window);
};
} // namespace plant
#endif
